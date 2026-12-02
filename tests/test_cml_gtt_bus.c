#include "cml_gtt_bus.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static bool allow(void *c,uint64_t a,size_t n,bool w) {
    (void)c;(void)a;(void)n;(void)w;return true;
}
int main(void) {
    struct gen9_gtt_window *g=gen9_gtt_window_create(2097152);assert(g);
    struct cml_gtt_bus b;uint32_t c=0;uint64_t v=0x2001,out=77;
    assert(!cml_gtt_bus_init(NULL,g));assert(!cml_gtt_bus_init(&b,NULL));
    assert(cml_gtt_bus_init(&b,g));
    assert(cml_gtt_bus_config(&b,0x10,4,false,&c) && c==4);
    assert(cml_gtt_bus_config(&b,0x14,4,false,&c) && c==0);
    c=0xd1ffffff;assert(cml_gtt_bus_config(&b,0x10,4,true,&c));
    assert(cml_gtt_bus_config(&b,0x10,4,false,&c) && c==0xd1000004);
    assert(!cml_gtt_bus_memory(&b,false,true,0xd1800000,8,true,&v));
    assert(!cml_gtt_bus_memory(&b,true,false,0xd1800000,8,true,&v));
    assert(!cml_gtt_bus_memory(&b,true,true,0xd1800000,8,false,&out) && out==77);
    assert(cml_gtt_bus_memory(&b,true,true,0xd1800000,8,true,&v));
    assert(cml_gtt_bus_memory(&b,true,true,0xd1800000,8,false,&out) && out==v);
    uint8_t ram[16384]={0},data[]={1,2,3};struct guest_memory m={ram,sizeof ram};
    assert(gen9_gtt_window_transfer(g,&m,0,data,3,true,allow,NULL));
    assert(!memcmp(ram+0x2000,data,3));
    /* Relocate above 4 GiB; old mapping disappears and table state survives. */
    c=1;assert(cml_gtt_bus_config(&b,0x14,4,true,&c));
    assert(!cml_gtt_bus_memory(&b,true,true,0xd1800000,8,false,&out));
    assert(cml_gtt_bus_memory(&b,true,true,0x1d1800000ULL,8,false,&out) && out==v);
    const uint64_t bad[]={0x1d1101008ULL,0x1d1200000ULL,0x1d17ffff8ULL,
        0x1d1800001ULL,0x1d1a00000ULL,0x1d2000000ULL,UINT64_MAX};
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++) {
        out=77;assert(!cml_gtt_bus_memory(&b,true,true,bad[i],8,false,&out) && out==77);
        assert(!cml_gtt_bus_memory(&b,true,true,bad[i],8,true,&v));
    }
    for(unsigned n=0;n<=16;n++)if(n!=8)
        assert(!cml_gtt_bus_memory(&b,true,true,0x1d1800000ULL,n,true,&v));
    /* Sizing writes change storage, preserve upper RW bits, and disable decode
     * of unsupported addresses rather than aliasing back to old/low bases. */
    c=UINT32_MAX;assert(cml_gtt_bus_config(&b,0x10,4,true,&c));
    assert(cml_gtt_bus_config(&b,0x14,4,true,&c));
    assert(cml_gtt_bus_config(&b,0x10,4,false,&c) && c==0xff000004);
    assert(cml_gtt_bus_config(&b,0x14,4,false,&c) && c==UINT32_MAX);
    assert(!cml_gtt_bus_memory(&b,true,true,0xffffffffff800000ULL,8,true,&v));
    assert(!cml_gtt_bus_memory(&b,true,true,0x7fff800000ULL,8,true,&v));
    c=0x7f;assert(cml_gtt_bus_config(&b,0x14,4,true,&c));
    assert(cml_gtt_bus_memory(&b,true,true,0x7fff800000ULL,8,false,&out) && out==v);
    /* Partial config accesses preserve neighboring bytes; fixed flags remain. */
    c=0x80;assert(cml_gtt_bus_config(&b,0x14,1,true,&c));
    assert(cml_gtt_bus_config(&b,0x14,2,false,&c) && c==0x80);
    assert(!cml_gtt_bus_memory(&b,true,true,0x80ff800000ULL,8,true,&v));
    struct cml_gtt_bus saved=b;
    c=0;assert(!cml_gtt_bus_config(&b,0x13,2,true,&c));
    assert(!cml_gtt_bus_config(&b,0x18,4,true,&c));
    c=0x100;assert(!cml_gtt_bus_config(&b,0x10,1,true,&c));
    assert(!memcmp(&saved,&b,sizeof b));
    assert(!cml_gtt_bus_config(NULL,0x10,4,false,&c));
    assert(!cml_gtt_bus_config(&b,0x10,4,false,NULL));
    assert(!cml_gtt_bus_memory(NULL,true,true,0,8,false,&out));
    assert(cml_gtt_bus_init(&b,g));
    assert(cml_gtt_bus_config(&b,0x10,4,false,&c) && c==4);
    assert(cml_gtt_bus_memory(&b,true,true,0x800000,8,false,&out) && out==v);
    gen9_gtt_window_destroy(g);
    puts("Comet Lake GGTT BAR sizing, relocation, decode gates and memory effects passed");
}
