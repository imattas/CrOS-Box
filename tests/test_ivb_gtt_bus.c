#include "ivb_gtt_bus.h"
#include <assert.h>
#include <stdio.h>
static void put(struct ivb_gtt_bus *b,unsigned off,unsigned n,uint32_t v) {
    assert(ivb_gtt_bus_config(b,off,n,true,&v));
}
static uint32_t get(struct ivb_gtt_bus *b,unsigned off,unsigned n) {
    uint32_t v=0xdeadbeef;assert(ivb_gtt_bus_config(b,off,n,false,&v));return v;
}
static bool allow(void *c,uint64_t a,size_t n,bool w,uint8_t attr) {
    (void)c;return a==0x2000 && n==1 && w && attr==2;
}
int main(void) {
    struct ivb_gtt_window *g=ivb_gtt_window_create(2097152);assert(g);
    struct ivb_gtt_bus b;assert(ivb_gtt_bus_reset_config(&b,g));
    assert(get(&b,0x10,4)==4 && get(&b,0x14,4)==0 && get(&b,4,2)==0);
    /* PCI sizing is normal writable address state, not a magic probe mode. */
    put(&b,0x10,4,UINT32_MAX);put(&b,0x14,4,UINT32_MAX);
    assert(get(&b,0x10,4)==0xffc00004 && get(&b,0x14,4)==UINT32_MAX);
    put(&b,0x10,4,0xd000000f);put(&b,0x14,4,1);
    assert(get(&b,0x10,4)==0xd0000004);
    uint32_t v=0x2003;
    assert(!ivb_gtt_bus_memory(&b,true,0x1d0200000ULL,4,true,&v));
    put(&b,4,2,2);
    assert(!ivb_gtt_bus_memory(&b,false,0x1d0200000ULL,4,true,&v));
    assert(ivb_gtt_bus_memory(&b,true,0x1d0200000ULL,4,true,&v));
    v=0;assert(ivb_gtt_bus_memory(&b,true,0x1d0200000ULL,4,false,&v) && v==0x2003);
    uint8_t ram[12288]={0},byte=0x9a;struct guest_memory m={ram,sizeof ram};
    assert(ivb_gtt_window_transfer(g,&m,0,&byte,1,true,allow,NULL));
    assert(ram[8192]==0x9a); /* The BAR write actually feeds address translation. */
    /* Relocation changes routing, while private table contents survive. */
    put(&b,0x13,1,0xe0);
    assert(!ivb_gtt_bus_memory(&b,true,0x1d0200000ULL,4,false,&v));
    assert(ivb_gtt_bus_memory(&b,true,0x1e0200000ULL,4,false,&v) && v==0x2003);
    const uint64_t bad[]={0x1e0000000ULL,0x1e0101008ULL,0x1e0200001ULL,
                          0x1e0400000ULL,UINT64_MAX};
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++) {
        v=0x55;assert(!ivb_gtt_bus_memory(&b,true,bad[i],4,false,&v) && v==0x55);
    }
    for(unsigned n=0;n<=8;n++)if(n!=4)
        assert(!ivb_gtt_bus_memory(&b,true,0x1e0200000ULL,n,true,&v));
    /* Last legal 39-bit BAR base and last entry. */
    put(&b,0x10,4,0xffc00000);put(&b,0x14,4,0x7f);
    v=0x12345003;assert(ivb_gtt_bus_memory(&b,true,0x7ffffffffcULL,4,true,&v));
    v=0;assert(ivb_gtt_bus_memory(&b,true,0x7ffffffffcULL,4,false,&v) && v==0x12345003);
    put(&b,0x14,4,0x80); /* RW reserved bits do not authorize >512 GiB access. */
    assert(get(&b,0x14,4)==0x80);
    assert(!ivb_gtt_bus_memory(&b,true,0x80ffffffffULL,4,true,&v));
    assert(!ivb_gtt_bus_memory(&b,true,0x80ffe00000ULL,4,true,&v));
    put(&b,4,2,0xffff);assert(get(&b,4,2)==0x407);
    put(&b,4,1,4);assert(get(&b,4,2)==0x404); /* MAE cleared independently. */
    put(&b,0x10,4,0xd0000000);put(&b,0x14,4,0);
    assert(!ivb_gtt_bus_memory(&b,true,0xd0200000,4,true,&v));
    const unsigned invalid[]={0,6,8,0x18,0x100};
    for(unsigned i=0;i<sizeof invalid/sizeof invalid[0];i++) {
        v=0x55;assert(!ivb_gtt_bus_config(&b,invalid[i],4,false,&v) && v==0x55);
    }
    assert(!ivb_gtt_bus_config(&b,5,2,true,&v));
    assert(!ivb_gtt_bus_config(&b,0x13,2,true,&v));
    v=256;assert(!ivb_gtt_bus_config(&b,4,1,true,&v));
    assert(get(&b,4,2)==0x404);
    assert(ivb_gtt_bus_reset_config(&b,g));
    assert(get(&b,0x10,4)==4 && get(&b,0x14,4)==0 && get(&b,4,2)==0);
    v=0;assert(ivb_gtt_window_access(g,0x200000,4,false,&v) && v==0x2003);
    assert(!ivb_gtt_bus_config(NULL,4,2,false,&v));
    assert(!ivb_gtt_bus_memory(NULL,true,0,4,false,&v));
    ivb_gtt_window_destroy(g);
    puts("Intel GTT BAR sizing, relocation, decode gates and config reset passed");
}
