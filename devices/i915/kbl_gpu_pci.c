#include "kbl_gpu_pci.h"
#include <string.h>
#include <stdlib.h>

#define GMADR_PAGE 4096u
#define GMADR_PAGES (0x10000000u/GMADR_PAGE)

bool kbl_gpu_pci_validate_ggtt_mapping(uint64_t bar_base,uint64_t bar_size,
    uint64_t ggtt_size,uint64_t mapped_base,uint64_t mapped_size,
    bool read,bool write) {
    const uint64_t page=0x1000;
    if(!bar_size || (bar_size&(bar_size-1)) || (bar_base&(bar_size-1)) ||
       (bar_size&((page)-1)) || !ggtt_size ||
       (ggtt_size!=0x200000 && ggtt_size!=0x400000 && ggtt_size!=0x800000) ||
       (mapped_base&(page-1)) || (mapped_size&(page-1)) ||
       mapped_size!=ggtt_size || !read || !write) return false;
    uint64_t upper=bar_base+bar_size/2;
    if(upper<bar_base || upper+ggtt_size<upper ||
       upper+ggtt_size>bar_base+bar_size) return false;
    return mapped_base==upper;
}

static uint32_t mask(unsigned n){return n==4?UINT32_MAX:(1u<<(n*8))-1u;}
static bool width(unsigned o,unsigned n){return (n==1||n==2||n==4)&&o<=256-n;}
static bool ring_reg(uint64_t o,unsigned *e,unsigned *r) {
    static const uint32_t bases[]={0x2000,0x4000,0x12000,0x1a000,0x22000};
    for(unsigned i=0;i<sizeof(bases)/sizeof(bases[0]);i++) {
        if(o>=bases[i]+0x30 && o<=bases[i]+0x3c && ((o-(bases[i]+0x30))%4)==0) {
            *e=i;*r=(unsigned)(o-(bases[i]+0x30))/4;return true;
        }
        if(o==bases[i]+0x74) {*e=i;*r=4;return true;}
        if(o==bases[i]+0x5c) {*e=i;*r=5;return true;}
        if(o==bases[i]+0x29c) {*e=i;*r=6;return true;}
        if(o==bases[i]+0xa8) {*e=i;*r=7;return true;}
    }
    return false;
}
static void pv_put(struct kbl_gpu_pci *g,unsigned o,uint64_t v,unsigned n) {
    for(unsigned i=0;i<n;i++)g->pvinfo[o+i]=(uint8_t)(v>>(8*i));
}
static bool pv_field(unsigned o,unsigned n,unsigned base,unsigned size) {
    return o>=base && o+n<=base+size;
}
static bool pv_read(const struct kbl_gpu_pci *g,unsigned o,unsigned n,uint64_t *v) {
    if(!v || o+n>0x1000 || !n)return false;
    /* i915_pvinfo.h: only the header and resource description are exposed
     * here. Reserved bytes remain an explicit unsupported access. */
    if(!pv_field(o,n,0,0x18) && !pv_field(o,n,0x40,0x14))return false;
    *v=0;for(unsigned i=0;i<n;i++)*v|=(uint64_t)g->pvinfo[o+i]<<(8*i);return true;
}
static bool g2v_notify(struct kbl_gpu_pci *g,uint32_t notification) {
    uint64_t root=g->pdp[0];
    switch(notification) {
    case 1: /* legacy guest probe notification; source handler is a no-op. */
        return true;
    case 4: /* VGT_G2V_PPGTT_L4_PAGE_TABLE_CREATE */
        if(!g->guest_memory || !root || (root&0xfff) ||
           !guest_ptr(g->guest_memory,root,4096))return false;
        g->ppgtt_active=true;return true;
    case 5: /* VGT_G2V_PPGTT_L4_PAGE_TABLE_DESTROY */
        if(!g->ppgtt_active)return false;
        g->ppgtt_active=false;g->execlist_context_active=false;return true;
    case 6: /* VGT_G2V_EXECLIST_CONTEXT_CREATE */
        if(!g->ppgtt_active ||
           !((uint64_t)g->execlist_context_descriptor_lo ||
             (uint64_t)g->execlist_context_descriptor_hi))return false;
        g->execlist_context_active=true;return true;
    case 7: /* VGT_G2V_EXECLIST_CONTEXT_DESTROY */
        if(!g->execlist_context_active)return false;
        g->execlist_context_active=false;return true;
    default:
        /* L3 notifications and unknown values require unsupported resource
         * types for this full-PPGTT Eve profile. */
        return false;
    }
}
static bool pv_write(struct kbl_gpu_pci *g,unsigned o,unsigned n,uint64_t v) {
    /* i915_pvinfo.h (pinned GVT contract): display_ready follows the
     * half-page response padding at offset 0x7e0.  The GVT handler accepts a
     * DWORD and emits a host display-owner event with boolean semantics. */
    if(o==0x7e4 && n==4) {
        g->display_ready = v ? 1u : 0u;
        pv_put(g,o,v,n);
        return true;
    }
    /* The pinned i915_pvinfo.h exposes PDP roots and an execlist context
     * descriptor as DWORD guest-to-host fields.  The source GVT handler
     * retains these values before a later g2v_notify consumes them. */
    if(n==4 && o>=0x818 && o<0x840 && !(o&3)) {
        pv_put(g,o,v,n);
        if(o<0x838) {
            unsigned slot=(o-0x818)/8;
            if(((o-0x818)&7)==0)
                g->pdp[slot]=(g->pdp[slot]&UINT64_C(0xffffffff00000000))|(uint32_t)v;
            else
                g->pdp[slot]=(g->pdp[slot]&UINT64_C(0xffffffff))|((uint64_t)(uint32_t)v<<32);
        } else if(o==0x838) g->execlist_context_descriptor_lo=(uint32_t)v;
        else if(o==0x83c) g->execlist_context_descriptor_hi=(uint32_t)v;
        return true;
    }
    if(o==0x7f8 && n==4 && g2v_notify(g,(uint32_t)v)) {
        pv_put(g,o,v,n);g->last_g2v_notify=(uint32_t)v;g->g2v_notifications++;return true;
    }
    return false;
}
bool kbl_gpu_pci_init(struct kbl_gpu_pci *g,struct gen9_gtt_window *w) {
    if(!g||!w)return false;
    memset(g,0,sizeof *g);g->window=w;
    /* Intel PRM: HWSTAM default is 0xffffffff (all HWSP interrupt bits
     * masked).  i915 programs this register during IRQ setup. */
    g->hwstam=UINT32_MAX;
    g->hwstam_bsd=UINT32_MAX;
    g->hwstam_blitter=UINT32_MAX;
    g->hwstam_vebox=UINT32_MAX;
    g->pvinfo_enabled=true;
    gen9_forcewake_init(&g->forcewake,0);
    /* The pinned GVT mul_force_wake_write handler publishes the low-half
     * request into its paired ACK register immediately. Mark the virtual KBL
     * domains ready for that documented virtual-GPU contract; this does not
     * claim physical power-well timing. */
    for(unsigned d=0;d<GEN9_FW_COUNT;d++)
        if(!gen9_forcewake_ready(&g->forcewake,d,true,false)) {
            kbl_gpu_pci_destroy(g);return false;
        }
    if(!pci_memory_bar_init(&g->bar,0x1000000,0xd0000000,true,false))return false;
    /* Intel documents 256 MiB as the default IGD aperture for this generation.
     * GMADR is a separate prefetchable BAR; its surface translation remains an
     * explicit stop until Eve-specific GGTT/fence evidence is available. */
    if(!pci_memory_bar_init(&g->gmadr,0x10000000,0xc0000000,true,true))return false;
    g->gmadr_pages=calloc(GMADR_PAGES,sizeof *g->gmadr_pages);
    if(!g->gmadr_pages)return false;
    g->display=kbl_display_domain_create();
    if(!g->display){kbl_gpu_pci_destroy(g);return false;}
    /* Values and offsets are from Intel's published i915_pvinfo.h/GVT
     * contract.  The virtual profile exposes its 256 MiB GMADR as the
     * mappable allocation and no hidden allocation. */
    pv_put(g,0,UINT64_C(0x4776544776544776),8);
    pv_put(g,8,1,2);pv_put(g,10,0,2);pv_put(g,12,1,4);pv_put(g,16,0x1c,4);
    pv_put(g,0x40,0,4);pv_put(g,0x44,0x10000000,4);
    pv_put(g,0x48,0,4);pv_put(g,0x4c,0,4);pv_put(g,0x50,4,4);
    return true;
}
void kbl_gpu_pci_set_pvinfo(struct kbl_gpu_pci *g,bool enabled) {
    if(g)g->pvinfo_enabled=enabled;
}
void kbl_gpu_pci_set_eve_topology(struct kbl_gpu_pci *g,bool enabled) {
    if(!g)return;
    g->eve_topology_inferred=enabled;
    if(enabled) {
        /* Public Eve reports identify Kaby Lake-Y GT2/24 EU graphics. This is
         * an explicit inferred profile, not a physical fuse dump. */
        g->eve_fuse2=UINT32_C(1)<<25;
        g->eve_eu_disable[0]=g->eve_eu_disable[1]=g->eve_eu_disable[2]=0;
        g->eve_dfsm=0;
    } else {
        g->eve_fuse2=0;g->eve_eu_disable[0]=g->eve_eu_disable[1]=g->eve_eu_disable[2]=0;
        g->eve_dfsm=0;
    }
}
void kbl_gpu_pci_destroy(struct kbl_gpu_pci *g) {
    if(!g)return;
    if(g->display){kbl_display_domain_destroy(g->display);g->display=NULL;}
    if(g->gmadr_pages){
        for(size_t i=0;i<GMADR_PAGES;i++)free(g->gmadr_pages[i]);
        free(g->gmadr_pages);g->gmadr_pages=NULL;
    }
}
bool kbl_gpu_pci_gmadr_access(struct kbl_gpu_pci *g,bool ready,uint64_t a,
                              unsigned n,bool write,uint64_t *v) {
    if(!g||!ready||!v||!g->gmadr_pages||(n!=1&&n!=2&&n!=4&&n!=8))return false;
    uint64_t o;if(!pci_memory_bar_translate(&g->gmadr,(g->command&2)!=0,a,n,&o))return false;
    if(o>=g->gmadr.size||n>g->gmadr.size-o)return false;
    if(write) {
        uint8_t bytes[8];memcpy(bytes,v,n);
        for(unsigned i=0;i<n;i++) {
            uint64_t translated;if(!gen9_fences_translate(&g->fences,o+i,&translated) ||
                translated>=g->gmadr.size)return false;
            size_t page=(size_t)(translated/GMADR_PAGE),in=(size_t)(translated%GMADR_PAGE);
            if(!g->gmadr_pages[page]) {
                g->gmadr_pages[page]=calloc(1,GMADR_PAGE);
                if(!g->gmadr_pages[page])return false;
            }
            g->gmadr_pages[page][in]=bytes[i];
        }
    } else {
        uint8_t bytes[8]={0};
        for(unsigned i=0;i<n;i++) {
            uint64_t translated;if(!gen9_fences_translate(&g->fences,o+i,&translated) ||
                translated>=g->gmadr.size)return false;
            size_t page=(size_t)(translated/GMADR_PAGE),in=(size_t)(translated%GMADR_PAGE);
            if(g->gmadr_pages[page])bytes[i]=g->gmadr_pages[page][in];
        }
        memcpy(v,bytes,n);
    }
    return true;
}
bool kbl_gpu_pci_bind_guest_memory(struct kbl_gpu_pci *g,struct guest_memory *m) {
    if(!g || !m || !m->data)return false;
    g->guest_memory=m;return true;
}
static void de_irq_update(struct kbl_gpu_pci *g) {
    bool level=(g->de_iir&g->de_ier&~g->de_imr&1u)!=0;
    if(level==g->vblank_irq_level)return;
    g->vblank_irq_level=level;
    if(g->vblank_irq)g->vblank_irq(g->vblank_irq_context,level);
}
static void gt_irq_update(struct kbl_gpu_pci *g) {
    bool level=(g->gt_iir&g->gt_ier&~g->gt_imr)!=0;
    if(level==g->gt_irq_level)return;
    g->gt_irq_level=level;
    if(g->gt_irq)g->gt_irq(g->gt_irq_context,level);
}
bool kbl_gpu_pci_set_vblank_irq(struct kbl_gpu_pci *g,kbl_vblank_irq irq,void *context) {
    if(!g)return false;
    g->vblank_irq=irq;g->vblank_irq_context=context;de_irq_update(g);return true;
}
bool kbl_gpu_pci_set_gt_irq(struct kbl_gpu_pci *g,kbl_gt_irq irq,void *context) {
    if(!g)return false;
    g->gt_irq=irq;g->gt_irq_context=context;gt_irq_update(g);return true;
}
bool kbl_gpu_pci_gt_raise(struct kbl_gpu_pci *g,uint32_t source) {
    if(!g || !source)return false;
    g->gt_iir|=source;gt_irq_update(g);return true;
}
bool kbl_gpu_pci_map_opregion(struct kbl_gpu_pci *g,
                              const struct eve_opregion *o,uint64_t asls) {
    if(!g || !g->guest_memory || !o || asls>UINT32_MAX)return false;
    if(!eve_opregion_map(o,g->guest_memory,asls))return false;
    g->asls=(uint32_t)asls;
    return true;
}
bool kbl_gpu_pci_ppgtt_translate(const struct kbl_gpu_pci *g,uint64_t va,uint64_t *physical) {
    if(!g || !g->ppgtt_active || !g->guest_memory || !g->pdp[0])return false;
    return gen8_ppgtt_translate(g->guest_memory,g->pdp[0],va,physical);
}
bool kbl_gpu_pci_display_advance(struct kbl_gpu_pci *g,uint64_t ticks) {
    if(!g || !g->display || !kbl_display_domain_advance(g->display,ticks))return false;
    if(kbl_display_domain_take_vblank(g->display)) {
        /* DE_PIPEA_VBLANK_IVB is bit 0 in the pinned i915 register header. */
        g->de_isr|=1u;
        if((g->de_ier&1u) && !(g->de_imr&1u)) {
            g->de_iir|=1u;de_irq_update(g);
        }
        /* PIPE_VBLANK_INTERRUPT_STATUS is bit 1 and its enable is bit 17. */
        if(g->pipe_a_enable&(1u<<17))g->pipe_a_stat|=1u<<1;
    }
    return true;
}
bool kbl_gpu_pci_display_frame_info(const struct kbl_gpu_pci *g,
    uint32_t *width,uint32_t *height,uint32_t *control) {
    return g && kbl_display_domain_frame_info(g->display,width,height,control);
}
bool kbl_gpu_pci_display_fetch_line(struct kbl_gpu_pci *g,unsigned row,
    void *out,size_t capacity,gen9_gtt_allow allow,void *context) {
    return g && g->guest_memory &&
        kbl_display_domain_fetch(g->display,g->window,g->guest_memory,row,
                                 out,capacity,allow,context);
}
bool kbl_gpu_pci_config_read(const struct kbl_gpu_pci *g,unsigned o,unsigned n,uint32_t *out) {
    if(!g||!out||!width(o,n))return false;
    /* GGC/GMCH_CTRL determines actual stolen-memory and GGTT sizes. The
     * KBL source profile has not established the firmware-programmed word. */
    if(o<0x52 && o+n>0x50)return false;
    uint32_t v=0;
    if(o<4) { uint32_t id=0x591e8086;memcpy(&v,(uint8_t *)&id+o,n);*out=v;return true; }
    if(o==4&&n<=2){*out=(uint32_t)g->command & mask(n);return true;}
    if(o>=8 && o+n<=12){uint32_t class_revision=0x03000002;memcpy(&v,(uint8_t *)&class_revision+o-8,n);*out=v;return true;}
    if(o>=0x10&&o<0x18) {
        if(o+n>0x18 || !pci_memory_bar_read(&g->bar,o-0x10,n,&v))return false;
        *out=v;return true;
    }
    if(o>=0x18&&o<0x20) {
        if(o+n>0x20 || !pci_memory_bar_read(&g->gmadr,o-0x18,n,&v))return false;
        *out=v;return true;
    }
    /* BAR4 is not implemented by this integrated function. PCI requires an
     * absent BAR to read as zero and ignore sizing/address writes. */
    if(o>=0x20&&o<0x28){*out=0;return true;}
    /* No expansion ROM is exposed by this profile. */
    if(o==0x30&&n==4){*out=0;return true;}
    if(o==0xfc&&n==4){*out=g->asls;return true;}
    if(o==0x3c&&n==1){*out=11;return true;}
    return false;
}
bool kbl_gpu_pci_config_write(struct kbl_gpu_pci *g,unsigned o,unsigned n,uint32_t v) {
    if(!g||!width(o,n)||v&~mask(n))return false;
    if(o==4&&(n==2||n==4)) {uint16_t next=(uint16_t)(v&0x407);g->command=next;return true;}
    if(o>=0x10&&o<0x18&&o+n<=0x18)return pci_memory_bar_write(&g->bar,o-0x10,n,v);
    if(o>=0x18&&o<0x20&&o+n<=0x20)return pci_memory_bar_write(&g->gmadr,o-0x18,n,v);
    if(o>=0x20&&o<0x28)return true;
    if(o==0x30&&n==4)return true;
    if(o==0xfc&&n==4){g->asls=v;return true;}
    return false;
}
bool kbl_gpu_pci_mmio(struct kbl_gpu_pci *g,bool ready,uint64_t a,unsigned n,bool w,uint64_t *v) {
    if(!g||!g->window||!ready||!v||!(g->command&2))return false;
    uint64_t o;if(!pci_memory_bar_translate(&g->bar,true,a,n,&o))return false;
    /* diagnostic removed after validation */
    if(o==0x941c && n==4) {
        if(!w) { *v=0; return true; }
        uint32_t request=(uint32_t)*v;
        if(!request || (request & ~UINT32_C(0x000000ff)))return false;
        /* The modeled engine is idle, so a reset request completes at the
         * register boundary. Preserve identity/topology, clear dynamic state. */
        g->gt_mode=0;
        g->gt_mode_gen7=0;
        g->gfx_mode=0;
        g->gfx_mode_gen7=0;
        g->cache_mode_0_gen7=0;
        g->cache_mode_1=0;
        g->cache_mode_0=0;
        g->chicken3=0;
        g->common_slice_chicken1=0;
        g->common_slice_chicken2=0;
        g->ff_slice_cs_chicken2=0;
        g->chicken_20dc=0;
        g->chicken_2470=0;
        g->gam_ecochk=0;
        g->gen8_cs_chicken1=0;
        g->gen9_csfe_chicken1=0;
        g->gen8_hdc_chicken1=0;
        g->gen9_wm_chicken3=0;
        g->hdc_chicken0=0;
        g->sq_chicken_mbcunit=0;
        g->gen8_row_chicken=0;
        g->gen7_row_chicken2=0;
        g->gen8_ucgctl6=0;
        g->ring_reset_ctl_blitter=0;
        g->ring_reset_ctl_bsd=0;
        g->ring_reset_ctl_vebox=0;
        g->hwstam=g->hwstam_bsd=g->hwstam_blitter=g->hwstam_vebox=UINT32_MAX;
        g->pgtbl_er=g->ipeir=g->eir=g->emr=g->esr=0;
        memset(g->ring_fault,0,sizeof g->ring_fault);
        memset(g->ring_dma_fadd,0,sizeof g->ring_dma_fadd);
        memset(g->ring_tail,0,sizeof g->ring_tail);
        memset(g->ring_head,0,sizeof g->ring_head);
        memset(g->ring_start,0,sizeof g->ring_start);
        memset(g->ring_ctl,0,sizeof g->ring_ctl);
        memset(g->ring_mode,0,sizeof g->ring_mode);
        memset(g->ring_imr,0,sizeof g->ring_imr);
        return true;
    }
    if(o==0x6c05c)
        return kbl_dpll_route_access(&g->dpll,true,o,n,w,(uint32_t *)v);
    /* CTC_MODE selects the Gen9 timestamp reference source and shift. */
    if(o==0xa26c && n==4) {
        if(w)return false;
        *v=g->ctc_mode;
        return true;
    }
    /* HSW_EDRAM_CAP: no Eve eDRAM capability has been established. */
    if(o==0x120010 && n==4) {
        if(w)return false;
        *v=g->edram_cap;
        return true;
    }
    if((o==0x40e0 || o==0x40e4) && n==4) {
        uint32_t *state=o==0x40e0 ? &g->private_pat_lo : &g->private_pat_hi;
        if(w)*state=(uint32_t)*v;
        else *v=*state;
        return true;
    }
    if((o==0x2098 || o==0x12098 || o==0x22098 || o==0x1a098) && n==4) {
        uint32_t *state=o==0x2098 ? &g->hwstam :
                        (o==0x12098 ? &g->hwstam_bsd :
                         (o==0x22098 ? &g->hwstam_blitter : &g->hwstam_vebox));
        if(w) *state=(uint32_t)*v;
        else *v=*state;
        return true;
    }
    /* Gen8 RING_FAULT_REG(engine): status is reset-cleared and is not writable
     * through this profile.  Do not synthesize a fault or acknowledge one. */
    if(o>=0x4094 && o<=0x4794 && ((o-0x4094)%0x100)==0 && n==4) {
        if(w)return false;
        *v=g->ring_fault[(o-0x4094)/0x100];
        return true;
    }
    /* PGTBL_ER is a reset-cleared page-table error status register.  It is
     * observable state only; no error or write-to-clear transition is inferred
     * for this profile. */
    if(o==0x2024 && n==4) {
        if(w)return false;
        *v=g->pgtbl_er;
        return true;
    }
    /* IPEIR_I965 is reset-cleared instruction-parser error status. */
    if(o==0x2064 && n==4) {
        if(w)return false;
        *v=g->ipeir;
        return true;
    }
    /* EIR is reset-cleared error-interrupt status.  i915 clears latched
     * causes by writing the observed bits back (write-one-to-clear). */
    if(o==0x20b0 && n==4) {
        if(w)g->eir &= ~((uint32_t)*v);
        else *v=g->eir;
        return true;
    }
    /* EMR is the error mask programmed by i915 during IRQ setup. */
    if(o==0x20b4 && n==4) {
        if(w)g->emr=(uint32_t)*v;
        else *v=g->emr;
        return true;
    }
    /* ESR remains a hardware status source with no established guest-clear
     * operation in this profile. */
    if(o==0x20b8 && n==4) {
        if(w)return false;
        *v=g->esr;
        return true;
    }
    /* The classic i915 global interrupt triplet is stateful even though this
     * profile does not synthesize any interrupt source. IER is the enable
     * register, IIR is write-one-to-clear pending identity, and ISR is a
     * read-only source/status view. */
    if(o==0x20a0 && n==4) {
        if(w)g->irq_ier=(uint32_t)*v;
        else *v=g->irq_ier;
        return true;
    }
    if(o==0x20a4 && n==4) {
        if(w)g->irq_iir &= ~((uint32_t)*v);
        else *v=g->irq_iir;
        return true;
    }
    if(o==0x20ac && n==4) {
        if(w)return false;
        *v=g->irq_isr;
        return true;
    }
    /* Gen6+ GT interrupt routing. IMR/IER retain software policy; GTIIR is
     * write-one-to-clear pending identity. No source bit is raised here. */
    if(o==0x44014 && n==4) {
        if(w)g->gt_imr=(uint32_t)*v;
        else *v=g->gt_imr;
        if(w)gt_irq_update(g);
        return true;
    }
    if(o==0x44018 && n==4) {
        if(w)g->gt_iir &= ~((uint32_t)*v);
        else *v=g->gt_iir;
        if(w)gt_irq_update(g);
        return true;
    }
    if(o==0x4401c && n==4) {
        if(w)g->gt_ier=(uint32_t)*v;
        else *v=g->gt_ier;
        if(w)gt_irq_update(g);
        return true;
    }
    /* Gen6 power-management interrupt routing. PMISR is source status;
     * PMIMR/PMIER retain policy and PMIIR acknowledges pending bits. */
    if(o==0x44020 && n==4) {
        if(w)return false;
        *v=g->pm_isr;
        return true;
    }
    if(o==0x44024 && n==4) {
        if(w)g->pm_imr=(uint32_t)*v;
        else *v=g->pm_imr;
        return true;
    }
    if(o==0x44028 && n==4) {
        if(w)g->pm_iir &= ~((uint32_t)*v);
        else *v=g->pm_iir;
        return true;
    }
    if(o==0x4402c && n==4) {
        if(w)g->pm_ier=(uint32_t)*v;
        else *v=g->pm_ier;
        return true;
    }
    /* Display-engine interrupt block. DEISR is source status, DEIMR/DEIER
     * retain policy, and DEIIR acknowledges pending identity bits. */
    if(o==0x44000 && n==4) {
        if(w)return false;
        *v=g->de_isr;
        return true;
    }
    if(o==0x44004 && n==4) {
        if(w)g->de_imr=(uint32_t)*v;
        else *v=g->de_imr;
        if(w)de_irq_update(g);
        return true;
    }
    if(o==0x44008 && n==4) {
        if(w)g->de_iir &= ~((uint32_t)*v);
        else *v=g->de_iir;
        if(w)de_irq_update(g);
        return true;
    }
    if(o==0x4400c && n==4) {
        if(w)g->de_ier=(uint32_t)*v;
        else *v=g->de_ier;
        if(w)de_irq_update(g);
        return true;
    }
    /* On Gen9 the global 0x20d0 location is GEN6_GT_MODE. */
    if(o==0x20d0 && n==4) {
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            /* i915 _MASKED_BIT_ENABLE/DISABLE encodes the selected mask in
             * bits 16:31 and the desired values in bits 0:15. */
            if(mask16)g->gt_mode=(g->gt_mode & ~mask16) | (x & mask16);
            else g->gt_mode=x;
        }
        else *v=g->gt_mode;
        return true;
    }
    /* GFX_MODE is an i915 masked-control register. Retain the selected bits,
     * but do not claim that a write performed TLB invalidation or GPU work. */
    if((o==0x2520 || o==0x229c) && n==4) {
        uint32_t *state=o==0x2520 ? &g->gfx_mode : &g->gfx_mode_gen7;
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            if(mask16)*state=(*state & ~mask16)|(x & mask16);
            else *state=x;
        } else *v=*state;
        return true;
    }
    /* Gen7 GT_MODE has the same documented masked-write encoding as the
     * global GEN6_GT_MODE register, but is a separate retained register. */
    if(o==0x7008 && n==4) {
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            if(mask16)g->gt_mode_gen7=(g->gt_mode_gen7 & ~mask16) | (x & mask16);
            else g->gt_mode_gen7=x;
        } else *v=g->gt_mode_gen7;
        return true;
    }
    /* GVT/i915 exposes the Gen7 cache-mode controls as F_MODE_MASK registers.
     * Keep each register independent; no cache policy or timing is inferred. */
    if((o==0x7000 || o==0x7004 || o==0x2120) && n==4) {
        uint32_t *state=o==0x7000 ? &g->cache_mode_0_gen7 :
                        (o==0x7004 ? &g->cache_mode_1 : &g->cache_mode_0);
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            if(mask16)*state=(*state & ~mask16)|(x & mask16);
            else *state=x;
        } else *v=*state;
        return true;
    }
    /* GVT/i915 marks these Gen7 workaround controls F_MODE_MASK as well. */
    if((o==0x2090 || o==0x7010 || o==0x7014) && n==4) {
        uint32_t *state=o==0x2090 ? &g->chicken3 :
                        (o==0x7010 ? &g->common_slice_chicken1 : &g->common_slice_chicken2);
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            if(mask16)*state=(*state & ~mask16)|(x & mask16);
            else *state=x;
        } else *v=*state;
        return true;
    }
    /* Additional GVT/i915 F_MODE_MASK controls.  Keep only documented
     * masked-register state; no rendering or cache effect is inferred. */
    if((o==0x20e4 || o==0x20dc || o==0x2470) && n==4) {
        uint32_t *state=o==0x20e4 ? &g->ff_slice_cs_chicken2 :
                        (o==0x20dc ? &g->chicken_20dc : &g->chicken_2470);
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            if(mask16)*state=(*state & ~mask16)|(x & mask16);
            else *state=x;
        } else *v=*state;
        return true;
    }
    /* GVT registers GAM_ECOCHK as command-accessible. Retain the documented
     * DWORD value, but do not infer cache/TLB or workaround side effects. */
    if(o==0x4090 && n==4) {
        if(w)*v=(g->gam_ecochk=(uint32_t)*v);
        else *v=g->gam_ecochk;
        return true;
    }
    /* GVT exposes GEN8_CS_CHICKEN1 as an F_MODE_MASK control. */
    if(o==0x2580 && n==4) {
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            if(mask16)g->gen8_cs_chicken1=(g->gen8_cs_chicken1&~mask16)|(x&mask16);
            else g->gen8_cs_chicken1=x;
        } else *v=g->gen8_cs_chicken1;
        return true;
    }
    /* The RCS CSFE_CHICKEN1 ring register is an F_MODE_MASK control at
     * base 0x2000 + 0xd4. */
    if(o==0x20d4 && n==4) {
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            if(mask16)g->gen9_csfe_chicken1=(g->gen9_csfe_chicken1&~mask16)|(x&mask16);
            else g->gen9_csfe_chicken1=x;
        } else *v=g->gen9_csfe_chicken1;
        return true;
    }
    /* GVT exposes GEN8_HDC_CHICKEN1 as an F_MODE_MASK control. */
    if(o==0x7304 && n==4) {
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            if(mask16)g->gen8_hdc_chicken1=(g->gen8_hdc_chicken1&~mask16)|(x&mask16);
            else g->gen8_hdc_chicken1=x;
        } else *v=g->gen8_hdc_chicken1;
        return true;
    }
    /* GVT exposes GEN9_WM_CHICKEN3 as an F_MODE_MASK control. */
    if(o==0x5588 && n==4) {
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            if(mask16)g->gen9_wm_chicken3=(g->gen9_wm_chicken3&~mask16)|(x&mask16);
            else g->gen9_wm_chicken3=x;
        } else *v=g->gen9_wm_chicken3;
        return true;
    }
    /* GVT exposes HDC_CHICKEN0 as an F_MODE_MASK control. */
    if(o==0x7300 && n==4) {
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            if(mask16)g->hdc_chicken0=(g->hdc_chicken0&~mask16)|(x&mask16);
            else g->hdc_chicken0=x;
        } else *v=g->hdc_chicken0;
        return true;
    }
    /* GVT exposes GEN7_SQ_CHICKEN_MBCUNIT_CONFIG as command-accessible. */
    if(o==0x9030 && n==4) {
        if(w)*v=(g->sq_chicken_mbcunit=(uint32_t)*v);
        else *v=g->sq_chicken_mbcunit;
        return true;
    }
    /* GVT exposes GEN8_ROW_CHICKEN as an F_MODE_MASK control. */
    if(o==0xe4f0 && n==4) {
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            if(mask16)g->gen8_row_chicken=(g->gen8_row_chicken&~mask16)|(x&mask16);
            else g->gen8_row_chicken=x;
        } else *v=g->gen8_row_chicken;
        return true;
    }
    /* GVT exposes GEN7_ROW_CHICKEN2 as an F_MODE_MASK control. */
    if(o==0xe4f4 && n==4) {
        if(w) {
            uint32_t x=(uint32_t)*v, mask16=x>>16;
            if(mask16)g->gen7_row_chicken2=(g->gen7_row_chicken2&~mask16)|(x&mask16);
            else g->gen7_row_chicken2=x;
        } else *v=g->gen7_row_chicken2;
        return true;
    }
    /* GVT exposes GEN8_UCGCTL6 as command-accessible. */
    if(o==0x9430 && n==4) {
        if(w)*v=(g->gen8_ucgctl6=(uint32_t)*v);
        else *v=g->gen8_ucgctl6;
        return true;
    }
    /* GVT exposes the four basic ring registers as plain per-engine state.
     * Store the contract only; no batch is fetched or executed. */
    if(n==4) {
        unsigned e,r;
        if(ring_reg(o,&e,&r)) {
            if(r>=4 && r!=6 && r!=7) {
                if(w)return false;
                *v=0;
                return true;
            }
            if(r==6) {
                uint32_t x=(uint32_t)*v, mask16=x>>16;
                if(!w){*v=g->ring_mode[e];return true;}
                if(mask16)g->ring_mode[e]=(g->ring_mode[e]&~mask16)|(x&mask16);
                else g->ring_mode[e]=x;
                return true;
            }
            if(r==7) {
                if(w)g->ring_imr[e]=(uint32_t)*v;else *v=g->ring_imr[e];
                return true;
            }
            uint32_t *state=r==0 ? &g->ring_tail[e] :
                            (r==1 ? &g->ring_head[e] :
                             (r==2 ? &g->ring_start[e] : &g->ring_ctl[e]));
            if(w)*state=(uint32_t)*v;else *v=*state;
            return true;
        }
    }
    /* Gen8 RING_RESET_CTL(BLT_RING_BASE).  i915 uses masked-write encoding:
     * bit 16 selects bit 0, and bit 0 sets/clears REQUEST_RESET.  The ring is
     * idle in this model, so READY_TO_RESET is observable while no request is
     * pending. */
    if((o==0x220d0 || o==0x120d0 || o==0x1a0d0) && n==4) {
        uint32_t *state=o==0x220d0 ? &g->ring_reset_ctl_blitter :
                        (o==0x120d0 ? &g->ring_reset_ctl_bsd : &g->ring_reset_ctl_vebox);
        if(w) {
            uint32_t x=(uint32_t)*v;
            if(x & (1u<<16)) {
                if(x & 1u)*state|=1u;
                else *state&=~1u;
                return true;
            }
            return false;
        }
        *v=*state | (1u<<1);
        return true;
    }
    /* DMA_FADD_I8XX(base) is a per-ring fault-address status register. */
    {
        static const unsigned fadd[] = {0x40d0,0x120d0,0x1a0d0,
                                        0x1c0d0,0x1c40d0,0x220d0,0x1d0d0};
        for(unsigned i=0;i<sizeof fadd/sizeof fadd[0];i++) {
            if(o==fadd[i] && n==4) {
                if(w)return false;
                *v=g->ring_dma_fadd[i];
                return true;
            }
        }
    }
    if(o==0x42300 && n==4) {
        if(w)g->fpga_dbg=(uint32_t)*v & UINT32_C(0x7fffffff);
        else *v=g->fpga_dbg;
        return true;
    }
    /* PIPEASTAT: low status bits are write-one-to-clear; upper-half enable
     * bits are retained as the driver programs them. */
    if(o==0x70024 && n==4) {
        if(w) {
            uint32_t x=(uint32_t)*v;
            g->pipe_a_stat&=~(x&0xffffu);
            if(x&0xffff0000u)g->pipe_a_enable=x&0xffff0000u;
        } else *v=g->pipe_a_stat|g->pipe_a_enable;
        return true;
    }
    if(g->eve_topology_inferred && n==4 && !w) {
        if(o==0x9120){*v=g->eve_fuse2;return true;}
        if(o==0x9134||o==0x9138||o==0x913c){*v=g->eve_eu_disable[(o-0x9134)/4];return true;}
        if(o==0x51000){*v=g->eve_dfsm;return true;}
    }
    if(o>=0x100000&&o<0x100100)
        return gen9_fences_access(&g->fences,true,o,n,w,(uint32_t *)v);
    if(n==4 && (o==0xa278 || o==0xa188 || o==0xa270 ||
                o==0xd84 || o==0x130044 || o==0xd88)) {
        uint32_t data=w?(uint32_t)*v:0;
        if(!gen9_forcewake_access(&g->forcewake,o,4,w,&data))return false;
        *v=data;return true;
    }
    if((o==0x45400||o==0x45404||o==0x70180||o==0x70188||o==0x70190||
        o==0x7019c||o==0x701a4||o==0x701ac) && n==4) {
        uint32_t value=(uint32_t)*v;
        if(!kbl_display_domain_access(g->display,o,4,w,&value))return false;
        *v=value;return true;
    }
    if(g->pvinfo_enabled && o>=0x78000 && o<0x79000) {
        if(w)return pv_write(g,(unsigned)(o-0x78000),n,*v);
        return pv_read(g,(unsigned)(o-0x78000),n,v);
    }
    /* Intel PRM Vol. 13, SW Virtualization Reserved MMIO range: physical
     * hardware has no register in 0x78000-0x78fff.  Non-SW-virtualized reads
     * return zero and writes are ignored.  Keep this behavior exclusive to
     * the native-like profile; the synthetic PVINFO profile above retains its
     * documented GVT contract. */
    if(!g->pvinfo_enabled && o>=0x78000 && o<0x79000) {
        if(!w)*v=0;
        return true;
    }
    if(o>=0x800000)return gen9_gtt_window_access(g->window,o,n,w,v);
    if(o==0x101008&&n==4&&w&&*v==1){g->flush_requests++;return true;}
    return false;
}
