#include "cml_graphics_mmio.h"
#include <string.h>
static bool cml_mmio_valid(const struct cml_graphics_mmio *b) {
    return b && b->gtt.bar.size==0x1000000 && b->gtt.bar.wide &&
        !b->gtt.bar.prefetch && gen9_gtt_window_disjoint(b->gtt.window,b,sizeof *b);
}
static bool cml_mmio_buffer(const struct cml_graphics_mmio *b,const void *p,size_t n) {
    if(!cml_mmio_valid(b) || !p || !gen9_gtt_window_disjoint(b->gtt.window,p,n))return false;
    uintptr_t x=(uintptr_t)p,y=(uintptr_t)b;
    return !(x<=y?y-x<n:x-y<sizeof *b);
}
static void gt_irq_update(struct cml_graphics_mmio *b) {
    bool level=b->dfsm_inferred && (b->gt_iir & b->gt_ier & ~b->gt_imr)!=0;
    if(level==b->gt_irq_level)return;
    b->gt_irq_level=level;
    if(b->gt_irq)b->gt_irq(b->gt_irq_context,level);
}
bool cml_graphics_mmio_init(struct cml_graphics_mmio *b,struct gen9_gtt_window *g,uint16_t scratch) {
    if(!b || !gen9_gtt_window_disjoint(g,b,sizeof *b))return false;
    struct cml_graphics_mmio next;
    memset(&next,0,sizeof next);
    if(!cml_gtt_bus_init(&next.gtt,g))return false;
    gen9_fences_reset(&next.fences,true);
    gen9_forcewake_init(&next.wake,scratch);
    *b=next;return true;
}
bool cml_graphics_mmio_config(struct cml_graphics_mmio *b,unsigned o,unsigned n,bool w,uint32_t *v) {
    if(!cml_mmio_buffer(b,v,sizeof *v))return false;
    return cml_gtt_bus_config(&b->gtt,o,n,w,v);
}
bool cml_graphics_mmio_gt_raise(struct cml_graphics_mmio *b,uint32_t source) {
    if(!b || !source || !b->dfsm_inferred)return false;
    b->gt_iir|=source;
    gt_irq_update(b);
    return true;
}
bool cml_graphics_mmio_set_gt_irq(struct cml_graphics_mmio *b,cml_gt_irq irq,void *context) {
    if(!b)return false;
    b->gt_irq=irq;b->gt_irq_context=context;
    gt_irq_update(b);
    return true;
}
bool cml_graphics_mmio_access(struct cml_graphics_mmio *b,bool e,bool r,bool q,
                              uint64_t a,unsigned n,bool w,uint64_t *v) {
    if(!cml_mmio_buffer(b,v,sizeof *v) || !r || (b->gtt.bar.base>>39))return false;
    uint64_t o;
    if(!pci_memory_bar_translate(&b->gtt.bar,e,a,n,&o))return false;
    if(o>=0x800000)return gen9_gtt_window_access(b->gtt.window,o,n,w,v);
    if(n!=4 || (w && *v>UINT32_MAX))return false;
    uint32_t data=w?(uint32_t)*v:0;
    bool ok;
    if(o==0x20d0 || o==0x7008) {
        if(!b->dfsm_inferred)return false;
        if(w) {
            /* GVT F_MODE_MASK: bits 31:16 select which low bits change. */
            uint32_t mask=data>>16;
            uint32_t *reg=o==0x20d0?&b->gt_mode:&b->gt_mode_gen7;
            *reg=(*reg&~mask)|(data&mask);
            data=*reg;
        } else data=o==0x20d0?b->gt_mode:b->gt_mode_gen7;
        ok=true;
    } else if(o==0x20b0) {
        if(!b->dfsm_inferred || (w && data!=0))return false;
        data=0;ok=true;
    } else if(o==0x2064) {
        if(!b->dfsm_inferred || (w && data!=0))return false;
        data=0;ok=true;
    } else if(o==0x2024) {
        if(!b->dfsm_inferred || (w && data!=0))return false;
        data=0;ok=true;
    } else if(o==0x4094||o==0x4194||o==0x4294||o==0x4394) {
        if(!b->dfsm_inferred || (w && data!=0))return false;
        data=0;ok=true;
    } else if(o==0x2098||o==0x12098||o==0x1c098||o==0x1a098||o==0x22098) {
        if(!b->dfsm_inferred)return false;
        if(w)b->hwstam=data;else data=b->hwstam;ok=true;
    } else if((o==0x9120)||(o>=0x9134&&o<=0x913c&&!(o&3))) {
        if(!b->dfsm_inferred || w)return false;
        data=0;ok=true;
    } else if(o==0xa26c) {
        if(!b->dfsm_inferred || w)return false;
        data=0;ok=true;
    } else if(o==0xc6204) {
        if(!b->dfsm_inferred)return false;
        if(w)b->rawclk=(uint32_t)data;else data=b->rawclk;ok=true;
    } else if(o==0xc2014) {
        if(!b->dfsm_inferred || w)return false;
        data=0;ok=true;
    } else if(o==0x51000) {
        if(!b->dfsm_inferred)return false;
        if(w)b->dfsm=data;else data=b->dfsm;ok=true;
    } else if(o==0x42300) {
        if(w) { b->fpga_dbg=data & ~UINT32_C(0x80000000); ok=true; }
        else { data=b->fpga_dbg; ok=true; }
    } else if(o==0x44010) {
        if(!b->dfsm_inferred || w)return false;
        data=b->gt_iir & b->gt_ier & ~b->gt_imr;ok=true;
    } else if(o==0x44014 || o==0x44018 || o==0x4401c) {
        if(!b->dfsm_inferred)return false;
        if(o==0x44014) {
            if(w)b->gt_imr=data;else data=b->gt_imr;
        } else if(o==0x44018) {
            if(w)b->gt_iir &= ~data;else data=b->gt_iir;
        } else {
            if(w)b->gt_ier=data;else data=b->gt_ier;
        }
        if(w)gt_irq_update(b);
        ok=true;
    } else if(o==0x101008) {
        /* i915 gen8_ggtt_invalidate() emits an uncached DWORD write of 1.
         * There is no guest-visible completion read in that source path, so
         * retain the request as state without claiming asynchronous hardware. */
        if(!w || data!=1)return false;
        b->flush_requests++;
        ok=true;
    } else if(o>=0x100000 && o<0x100100)
        ok=gen9_fences_access(&b->fences,q,o,n,w,&data);
    else
        ok=gen9_forcewake_access(&b->wake,o,n,w,&data);
    if(ok && !w)*v=data;
    return ok;
}
