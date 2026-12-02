#include "cml_graphics_mmio.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static bool allow(void *c,uint64_t a,size_t n,bool w) {
    (void)c;(void)a;(void)n;(void)w;return true;
}
static uint64_t base=0xd1000000;
static unsigned irq_calls;
static bool irq_last;
static void gt_irq(void *ctx,bool level) {
    assert(ctx==&irq_calls);irq_calls++;irq_last=level;
}
static bool access(struct cml_graphics_mmio *b,uint64_t o,unsigned n,bool w,uint64_t *v) {
    return cml_graphics_mmio_access(b,true,true,true,base+o,n,w,v);
}
static void put(struct cml_graphics_mmio *b,uint64_t o,unsigned n,uint64_t v) {
    assert(access(b,o,n,true,&v));
}
static uint64_t get(struct cml_graphics_mmio *b,uint64_t o,unsigned n) {
    uint64_t v=UINT64_MAX;assert(access(b,o,n,false,&v));return v;
}
static void bad(struct cml_graphics_mmio *b,uint64_t o,unsigned n,bool w) {
    struct cml_graphics_mmio before=*b;uint64_t v=77;
    assert(!access(b,o,n,w,&v));
    assert(v==77 && !memcmp(b,&before,sizeof before));
}
int main(void) {
    struct gen9_gtt_window *g=gen9_gtt_window_create(2097152);assert(g);
    struct cml_graphics_mmio b={0};
    assert(!gen9_gtt_window_disjoint(NULL,&b,sizeof b));
    assert(!gen9_gtt_window_disjoint(g,NULL,sizeof b));
    assert(!gen9_gtt_window_disjoint(g,&b,0));
    assert(!gen9_gtt_window_disjoint(g,(uint8_t *)g+1,8));
    assert(!cml_graphics_mmio_init(NULL,g,0));
    assert(!cml_graphics_mmio_init(&b,NULL,0));
    assert(!cml_graphics_mmio_init((struct cml_graphics_mmio *)g,g,0));
    assert(cml_graphics_mmio_init(&b,g,0xa55a));
    uint32_t cfg=(uint32_t)base;
    assert(cml_graphics_mmio_config(&b,0x10,4,true,&cfg));
    assert(cml_graphics_mmio_config(&b,0x10,4,false,&cfg) && cfg==(uint32_t)(base|4));
    /* Wake request through BAR, delayed ack through that same BAR. */
    put(&b,0xa278,4,0x10001);assert(get(&b,0xd84,4)==0);
    assert(gen9_forcewake_ready(&b.wake,GEN9_FW_RENDER,true,true));
    assert(get(&b,0xd84,4)==1 && get(&b,0x130044,4)==0xa55a0000);
    /* GGTT and fences work without GT/media forcewake. Unknown PTEs stay unknown. */
    bad(&b,0x800000,8,false);
    put(&b,0x800000,8,0x2001);assert(get(&b,0x800000,8)==0x2001);
    put(&b,0x100004,4,3);put(&b,0x100000,4,1);
    assert(get(&b,0x100004,4)==3 && get(&b,0x100000,4)==1);
    uint8_t ram[16384]={0},data[]={9,8,7};struct guest_memory m={ram,sizeof ram};
    assert(gen9_gtt_window_transfer(g,&m,0,data,sizeof data,true,allow,NULL));
    assert(!memcmp(ram+0x2000,data,sizeof data));
    /* BAR gates affect all blocks and failures cannot change their state. */
    const uint64_t offsets[]={0xa278,0x100000,0x800000};
    for(unsigned i=0;i<3;i++) {
        unsigned n=i==2?8:4;uint64_t v=0;
        struct cml_graphics_mmio before=b;
        assert(!cml_graphics_mmio_access(&b,false,true,true,base+offsets[i],n,true,&v));
        assert(!cml_graphics_mmio_access(&b,true,false,true,base+offsets[i],n,true,&v));
        assert(!memcmp(&b,&before,sizeof b));
    }
    uint64_t v=0;struct cml_graphics_mmio before=b;
    assert(!cml_graphics_mmio_access(&b,true,true,false,base+0x100000,4,true,&v));
    assert(!memcmp(&b,&before,sizeof b));
    /* The documented Gen9 invalidation request is a write-only DWORD 1.
     * It records a request; no completion status is invented. */
    assert(b.flush_requests==0);put(&b,0x101008,4,1);assert(b.flush_requests==1);
    put(&b,0x101008,4,1);assert(b.flush_requests==2);
    bad(&b,0x101008,4,false);uint64_t bad_flush=2;
    assert(!access(&b,0x101008,4,true,&bad_flush) && bad_flush==2 && b.flush_requests==2);
    const uint64_t unknown[]={0,0x2030,0xa008,0x200000,0x7ffff8,0xa00000,0x1000000};
    for(unsigned i=0;i<sizeof unknown/sizeof unknown[0];i++) {
        bad(&b,unknown[i],4,true);bad(&b,unknown[i],4,false);
    }
    bad(&b,0xd84,4,true);bad(&b,0xa278,4,false);
    bad(&b,0xa278,8,true);bad(&b,0x100000,8,true);bad(&b,0x800000,4,true);
    bad(&b,0xa279,4,true);bad(&b,0x800001,8,true);
    v=UINT64_C(1)<<32;assert(!access(&b,0xa278,4,true,&v));
    assert(!access(&b,0xd84,4,false,(uint64_t *)&b));
    b.dfsm_inferred=true;
    uint64_t gtirq=0x55;
    assert(access(&b,0x44014,4,false,&gtirq)&&gtirq==0);
    gtirq=0x21;assert(access(&b,0x44014,4,true,&gtirq));
    gtirq=0;assert(access(&b,0x44014,4,false,&gtirq)&&gtirq==0x21);
    b.gt_iir=3;gtirq=1;assert(access(&b,0x44018,4,true,&gtirq));
    gtirq=0;assert(access(&b,0x44018,4,false,&gtirq)&&gtirq==2);
    gtirq=0x11;assert(access(&b,0x4401c,4,true,&gtirq));
    gtirq=0;assert(access(&b,0x4401c,4,false,&gtirq)&&gtirq==0x11);
    /* Owner-supplied GT sources latch in GTIIR; GTISR exposes only enabled,
     * unmasked pending sources. A mask does not discard pending identity. */
    gtirq=0x4;assert(access(&b,0x44014,4,true,&gtirq));
    gtirq=0x2;assert(access(&b,0x44018,4,true,&gtirq));
    assert(cml_graphics_mmio_gt_raise(&b,0x5));
    gtirq=0;assert(access(&b,0x44018,4,false,&gtirq)&&gtirq==0x5);
    gtirq=0;assert(access(&b,0x44010,4,false,&gtirq)&&gtirq==0x1);
    gtirq=0x1;assert(access(&b,0x44018,4,true,&gtirq));
    gtirq=0;assert(access(&b,0x44010,4,false,&gtirq)&&gtirq==0);
    irq_calls=0;irq_last=false;
    assert(cml_graphics_mmio_set_gt_irq(&b,gt_irq,&irq_calls));
    gtirq=0x1;assert(access(&b,0x4401c,4,true,&gtirq));
    assert(cml_graphics_mmio_gt_raise(&b,0x1));
    assert(irq_calls==1&&irq_last);
    gtirq=0x1;assert(access(&b,0x44018,4,true,&gtirq));
    assert(irq_calls==2&&!irq_last);
    assert(cml_graphics_mmio_set_gt_irq(&b,NULL,NULL));
    assert(!cml_graphics_mmio_set_gt_irq(NULL,gt_irq,&irq_calls));
    assert(!cml_graphics_mmio_gt_raise(&b,0));
    b.dfsm_inferred=false;assert(!cml_graphics_mmio_gt_raise(&b,1));
    b.dfsm_inferred=true;
    gtirq=0x55;assert(!access(&b,0x44014,2,false,&gtirq)&&gtirq==0x55);
    assert(!access(&b,0xd84,4,false,(uint64_t *)g));
    assert(!cml_graphics_mmio_config(&b,0x10,4,false,(uint32_t *)&b));
    assert(!cml_graphics_mmio_config(&b,0x10,4,false,(uint32_t *)g));
    /* Relocation keeps every block's state and invalidates the former decode. */
    cfg=1;assert(cml_graphics_mmio_config(&b,0x14,4,true,&cfg));
    bad(&b,0xd84,4,false);base+=UINT64_C(1)<<32;
    assert(get(&b,0xd84,4)==1 && get(&b,0x800000,8)==0x2001);
    assert(get(&b,0x100000,4)==1);
    cfg=0x80;assert(cml_graphics_mmio_config(&b,0x14,4,true,&cfg));
    bad(&b,0xd84,4,false);
    assert(!cml_graphics_mmio_access(&b,true,true,true,UINT64_C(0x80d1000d84),4,false,&v));
    assert(!cml_graphics_mmio_access(NULL,true,true,true,0,4,false,&v));
    assert(!access(&b,0xd84,4,false,NULL));
    assert(!cml_graphics_mmio_config(&b,0x10,4,false,NULL));
    /* A fresh host owner preserves the borrowed table. This is not a GPU reset. */
    assert(cml_graphics_mmio_init(&b,g,0));base=0;
    assert(get(&b,0x800000,8)==0x2001);
    assert(get(&b,0x100000,4)==0 && get(&b,0xd84,4)==0);
    before=b;cfg=0;
    assert(!cml_graphics_mmio_config(&b,0x18,4,true,&cfg));
    assert(!cml_graphics_mmio_config(&b,0x13,2,true,&cfg));
    assert(!memcmp(&b,&before,sizeof b));
    for(unsigned n=0;n<=16;n++)if(n!=4)bad(&b,0xd84,n,false);
    for(unsigned n=0;n<=16;n++)if(n!=8)bad(&b,0x800000,n,false);
    gen9_gtt_window_destroy(g);
    puts("Unified Intel BAR: wake, fences, GGTT, real RAM effects and failure isolation passed");
}
