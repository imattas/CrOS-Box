#include "ivb_gtt_window.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static bool allow(void *c,uint64_t a,size_t n,bool w,uint8_t attr) {
    (void)c;(void)a;(void)n;(void)w;return attr==2;
}
int main(void) {
    assert(!ivb_gtt_window_create(0));
    assert(!ivb_gtt_window_create(4096));
    assert(!ivb_gtt_window_create(3*1024*1024));
    for(unsigned mb=1;mb<=2;mb++) {
        struct ivb_gtt_window *g=ivb_gtt_window_create(mb*1024*1024);
        assert(g);
        uint32_t v=0xaabbccdd;
        assert(!ivb_gtt_window_access(g,0x200000,4,false,&v) && v==0xaabbccdd);
        v=0x1003;
        assert(ivb_gtt_window_access(g,0x200000,4,true,&v));
        v=0;
        assert(ivb_gtt_window_access(g,0x200000,4,false,&v) && v==0x1003);
        /* Literal BAR-boundary cases catch wrong offset/size decoding. */
        const uint64_t bad[]={0,0x101008,0x1ffffc,0x200001,0x400000,UINT64_MAX};
        for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++)for(unsigned w=0;w<2;w++) {
            v=0xdeadbeef;
            assert(!ivb_gtt_window_access(g,bad[i],4,w!=0,&v) && v==0xdeadbeef);
        }
        for(unsigned width=0;width<=8;width++)if(width!=4) {
            v=7;assert(!ivb_gtt_window_access(g,0x200000,width,true,&v));
        }
        assert(!ivb_gtt_window_access(g,0x200000,4,false,NULL));
        v=0xfffffffe; /* Invalid PTE is still writable and readable. */
        uint64_t last=0x200000+mb*1024*1024-4;
        assert(ivb_gtt_window_access(g,last,4,true,&v));v=0;
        assert(ivb_gtt_window_access(g,last,4,false,&v) && v==0xfffffffe);
        assert(!ivb_gtt_window_access(g,last+4,4,true,&v));
        uint8_t ram[12288]={0},output[2]={0xcc,0xdd},input[2]={0x12,0x34};
        struct guest_memory m={ram,sizeof ram};
        /* Unknown second entry must not partially modify memory or output. */
        assert(!ivb_gtt_window_transfer(g,&m,4095,input,2,true,allow,NULL));
        assert(ram[8191]==0);
        assert(!ivb_gtt_window_transfer(g,&m,4095,output,2,false,allow,NULL));
        assert(output[0]==0xcc && output[1]==0xdd);
        v=0x2003;assert(ivb_gtt_window_access(g,0x200004,4,true,&v));
        assert(ivb_gtt_window_transfer(g,&m,4095,input,2,true,allow,NULL));
        assert(ram[8191]==0x12 && ram[8192]==0x34);
        assert(ivb_gtt_window_transfer(g,&m,4095,output,2,false,allow,NULL));
        assert(!memcmp(input,output,2));
        /* Replacement PTE must redirect the next transfer, not use stale state. */
        v=3;assert(ivb_gtt_window_access(g,0x200000,4,true,&v));
        input[0]=0x56;
        assert(ivb_gtt_window_transfer(g,&m,4095,input,1,true,allow,NULL));
        assert(ram[4095]==0x56 && ram[8191]==0x12);
        /* Known but unauthorized attributes and out-of-RAM physical pages
         * must preserve the entire cross-page write and read destination. */
        const uint32_t rejected[]={0x2005,0x3003};
        for(unsigned i=0;i<2;i++) {
            v=rejected[i];assert(ivb_gtt_window_access(g,0x200004,4,true,&v));
            input[0]=0x78;output[0]=0xaa;output[1]=0xbb;
            assert(!ivb_gtt_window_transfer(g,&m,4095,input,2,true,allow,NULL));
            assert(ram[4095]==0x56 && ram[8192]==0x34);
            assert(!ivb_gtt_window_transfer(g,&m,4095,output,2,false,allow,NULL));
            assert(output[0]==0xaa && output[1]==0xbb);
        }
        /* Last table entry and bitmap byte, not merely low entries. */
        v=3;assert(ivb_gtt_window_access(g,last,4,true,&v));
        uint64_t end=(uint64_t)mb*1024*1024*1024;
        assert(ivb_gtt_window_transfer(g,&m,end-1,input,1,true,allow,NULL));
        assert(ram[4095]==0x78);
        assert(!ivb_gtt_window_transfer(g,&m,end,input,1,true,allow,NULL));
        v=0x55;
        assert(!ivb_gtt_window_access(g,last-4,4,false,&v) && v==0x55);
        assert(!ivb_gtt_window_transfer(g,&m,0,input,1,true,NULL,NULL));
        v=0;assert(ivb_gtt_window_access(g,0x200000,4,true,&v));
        assert(!ivb_gtt_window_transfer(g,&m,0,input,1,true,allow,NULL));
        assert(!ivb_gtt_window_transfer(g,&m,0,input,0,true,allow,NULL));
        assert(!ivb_gtt_window_transfer(g,&m,UINT64_MAX,input,2,true,allow,NULL));
        ivb_gtt_window_destroy(g);
    }
    uint32_t v=1;
    assert(!ivb_gtt_window_access(NULL,0x200000,4,true,&v));
    ivb_gtt_window_destroy(NULL);
    puts("Ivy Bridge GTT window publication, replacement and boundaries passed");
}
