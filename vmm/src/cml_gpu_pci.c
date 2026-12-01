#include "cml_gpu_pci.h"
#include <string.h>

static void cml_pv_put(struct cml_gpu_pci *g,unsigned o,uint64_t v,unsigned n) {
    for(unsigned i=0;i<n;i++)g->pvinfo[o+i]=(uint8_t)(v>>(8*i));
}
static bool cml_pv_field(unsigned o,unsigned n,unsigned base,unsigned size) {
    return o>=base && n<=size && o-base<=size-n;
}
static bool cml_pv_read(const struct cml_gpu_pci *g,unsigned o,unsigned n,uint64_t *v) {
    if(!g||!v||!(n==1||n==2||n==4||n==8)||o&(n-1)||o>0x1000-n)return false;
    if(!cml_pv_field(o,n,0,0x18) && !cml_pv_field(o,n,0x40,0x14))return false;
    *v=0;for(unsigned i=0;i<n;i++)*v|=(uint64_t)g->pvinfo[o+i]<<(8*i);return true;
}
static bool cml_pv_write(struct cml_gpu_pci *g,unsigned o,unsigned n,uint64_t v) {
    if(!g||n!=4||(o&3)||o>0x1000-n||v>UINT32_MAX)return false;
    if(o==0x7e4) { g->display_ready=(uint32_t)(v?1:0);cml_pv_put(g,o,v,n);return true; }
    if(o==0x7f8) { g->last_g2v_notify=(uint32_t)v;g->g2v_notifications++;cml_pv_put(g,o,v,n);return true; }
    if(o>=0x818&&o<0x840&&!(o&3)) { cml_pv_put(g,o,v,n);return true; }
    return false;
}

static uint32_t cml_pci_mask(unsigned n) { return n==4?UINT32_MAX:(1u<<(n*8))-1u; }
static bool cml_pci_width(unsigned o,unsigned n) {
    return (n==1||n==2||n==4) && o<=256-n && !(o&(n-1));
}
bool cml_host_bridge_bdf_match(uint32_t a) { return (a&0x80ffff00u)==0x80000000u; }
void cml_host_bridge_init(struct cml_host_bridge *b) { if(b){b->command=0;b->mchbar=0;} }
bool cml_host_bridge_config_read(const struct cml_host_bridge *b,unsigned o,unsigned n,uint32_t *out) {
    if(!b||!out||!cml_pci_width(o,n))return false; uint32_t v=0;
    for(unsigned i=0;i<n;i++){ unsigned at=o+i; uint8_t x;
        if(at<4)x=(uint8_t)(UINT32_C(0x9b448086)>>(8*at));
        else if(at<6)x=(uint8_t)(b->command>>(8*(at-4)));
        else if(at<8)x=0;
        else if(at<12)x=(uint8_t)(UINT32_C(0x06000002)>>(8*(at-8)));
        else if(at<0x48)x=0;
        else if(at<0x50)x=(uint8_t)(b->mchbar>>(8*(at-0x48)));
        else return false;
        v|=(uint32_t)x<<(8*i);
    }
    *out=v; return true;
}
bool cml_host_bridge_config_write(struct cml_host_bridge *b,unsigned o,unsigned n,uint32_t v) {
    if(!b||!cml_pci_width(o,n)||v&~cml_pci_mask(n))return false;
    if(o==4&&(n==2||n==4)){b->command=(uint16_t)(v&0x407u);return true;}
    if(o>=0x10&&o<0x48)return true;
    if(o>=0x48&&o+n<=0x50){uint64_t x=b->mchbar;
        for(unsigned i=0;i<n;i++){unsigned sh=8*(o+i-0x48);x=(x&~(UINT64_C(0xff)<<sh))|((uint64_t)((v>>(8*i))&0xff)<<sh);}
        b->mchbar=x&UINT64_C(0x0000007fffff8001);return true;}
    return false;
}
bool cml_pch_bdf_match(uint32_t a) {
    /* 00:1f.0 ISA bridge, the CNP-compatible PCH function i915 scans. */
    return (a&0x80ffff00u)==0x8000f800u;
}
uint32_t cml_pch_config_read(unsigned o,unsigned n) {
    if(!cml_pci_width(o,n))return UINT32_MAX;
    if(o<4) { uint32_t id=0xa3058086;uint32_t v=0;memcpy(&v,(uint8_t *)&id+o,n);return v; }
    if(o>=8&&o<0xc) { uint32_t cc=0x06010000;uint32_t v=0;memcpy(&v,(uint8_t *)&cc+(o-8),n);return v; }
    if(o==4&&n<=2)return 0;
    return 0;
}
bool cml_pch_config_write(unsigned o,unsigned n,uint32_t value) {
    if(!cml_pci_width(o,n))return false;
    /* The minimal PCH profile has no implemented memory/ROM BARs. PCI
     * enumeration is allowed to size absent BARs and must observe no decode. */
    if((o>=0x10&&o<0x28)||(o==0x30&&n==4))return true;
    if(o!=4||n>2)return false;
    return !(value&~cml_pci_mask(n));
}
bool cml_gpu_pci_bdf_match(uint32_t a) {
    /* CF8 address: enable bit, bus 0, device 2, function 0, register 0. */
    return (a&0x80ffff00u)==0x80001000u;
}

bool cml_gpu_pci_init(struct cml_gpu_pci *g,struct gen9_gtt_window *w,uint64_t ram_bytes) {
    if(!g||!w||ram_bytes<UINT64_C(0x40000000))return false;
    memset(g,0,sizeof *g);g->window=w;
    /* Published CML-U GT2 matching profile: 64 MiB DSM, 8 MiB GSM, 1 GiB
     * installed RAM.  The snapshot is configured input, not a physical reset
     * default; owners may use a different documented layout by rebuilding the
     * component profile. */
    if(!cml_igd_memory_configure(&g->stolen,0x2c0,0x40000000,0x3c000000,
                                 0x3b800000,ram_bytes) ||
       !cml_graphics_mmio_init(&g->graphics,w,0) ||
       !cml_gmadr_init(&g->gmadr,w,1))return false;
    gen9_fences_reset(&g->fences,true);
    cml_pv_put(g,0,UINT64_C(0x4776544776544776),8);
    cml_pv_put(g,8,1,2);cml_pv_put(g,10,0,2);cml_pv_put(g,12,1,4);cml_pv_put(g,16,0x1c,4);
    cml_pv_put(g,0x40,0,4);cml_pv_put(g,0x44,0x10000000,4);
    cml_pv_put(g,0x48,0,4);cml_pv_put(g,0x4c,0,4);cml_pv_put(g,0x50,4,4);
    return true;
}
bool cml_gpu_pci_preassign_bars(struct cml_gpu_pci *g) {
    uint32_t gtt=0xd0000000u,gmadr=0xc0000000u;
    if(!g)return false;
    /* These are the component's already-tested virtual apertures.  This
     * helper models firmware assigning resources; it does not claim they are
     * physical CML reset values. */
    return cml_gtt_bus_config(&g->graphics.gtt,0x10,4,true,&gtt) &&
           cml_gmadr_config(&g->gmadr,0x18,4,true,&gmadr);
}
void cml_gpu_pci_set_pvinfo(struct cml_gpu_pci *g,bool enabled) { if(g)g->pvinfo_enabled=enabled; }
void cml_gpu_pci_set_inferred(struct cml_gpu_pci *g,bool enabled) { if(g){g->graphics.dfsm_inferred=enabled;if(enabled)g->graphics.hwstam=UINT32_MAX;} }
void cml_gpu_pci_destroy(struct cml_gpu_pci *g) { (void)g; }
bool cml_gpu_pci_bind_guest_memory(struct cml_gpu_pci *g,struct guest_memory *m) {
    if(!g||!m||!m->data)return false;g->guest_memory=m;return true;
}
uint32_t cml_gpu_pci_config_read(const struct cml_gpu_pci *g,unsigned o,unsigned n) {
    uint32_t v=0;
    if(!g||!cml_pci_width(o,n))return UINT32_MAX;
    if(o<4) { uint32_t id=0x9b418086;memcpy(&v,(uint8_t *)&id+o,n);return v; }
    if(o==4&&n<=2)return g->command&cml_pci_mask(n);
    if(o>=8&&o<0xc) {
        uint32_t class_revision=0x03000002;
        memcpy(&v,(uint8_t *)&class_revision+(o-8),n);return v;
    }
    if((o>=0x50&&o<0x52)||(o>=0x5c&&o<0x60))
        return cml_igd_memory_read(&g->stolen,true,o,n,&v)?v:UINT32_MAX;
    if(o>=0x10&&o<0x18) {
        if(o+n>0x18)return UINT32_MAX;
        return pci_memory_bar_read(&g->graphics.gtt.bar,o-0x10,n,&v)?v:UINT32_MAX;
    }
    if(o>=0x18&&o<0x20) {
        if(o+n>0x20)return UINT32_MAX;
        return cml_gmadr_config((struct cml_gmadr *)&g->gmadr,o,n,false,&v)?v:UINT32_MAX;
    }
    if(o>=0x20&&o<0x28)return 0;
    if(o==0x30&&n==4)return 0;
    if(o==0x3c&&n==1)return 11;
    return 0;
}
bool cml_gpu_pci_config_write(struct cml_gpu_pci *g,unsigned o,unsigned n,uint32_t v) {
    if(!g||!cml_pci_width(o,n)||v&~cml_pci_mask(n))return false;
    if(o==4&&(n==2||n==4)) { g->command=(uint16_t)(v&0x407);return true; }
    if(o>=0x10&&o<0x18&&o+n<=0x18)
        return cml_gtt_bus_config(&g->graphics.gtt,o,n,true,&v);
    if(o>=0x18&&o<0x20&&o+n<=0x20)
        return cml_gmadr_config(&g->gmadr,o,n,true,&v);
    if(o>=0x20&&o<0x28)return true;
    if(o==0x30&&n==4)return true;
    return false;
}
bool cml_gpu_pci_mmio(struct cml_gpu_pci *g,bool ready,bool quiescent,
                      uint64_t a,unsigned n,bool w,uint64_t *v) {
    if(!g||!(g->command&2))return false;
    if(g->pvinfo_enabled && a>=g->graphics.gtt.bar.base+0x78000 &&
       a<g->graphics.gtt.bar.base+0x79000) {
        unsigned o=(unsigned)(a-g->graphics.gtt.bar.base-0x78000);
        return w?cml_pv_write(g,o,n,*v):cml_pv_read(g,o,n,v);
    }
    return cml_graphics_mmio_access(&g->graphics,true,ready,quiescent,a,n,w,v);
}
bool cml_gpu_pci_gmadr(struct cml_gpu_pci *g,bool ready,uint64_t a,unsigned n,
                       bool w,void *p,gen9_gtt_allow allow,void *ctx) {
    if(!g||!(g->command&2)||!g->guest_memory)return false;
    return cml_gmadr_transfer(&g->gmadr,true,ready,&g->fences,g->guest_memory,
                              a,p,n,w,allow,ctx);
}
bool cml_gpu_pci_host_memory_read(const struct cml_gpu_pci *g,unsigned o,unsigned n,uint32_t *v) {
    return g && cml_igd_memory_read(&g->stolen,false,o,n,v);
}
