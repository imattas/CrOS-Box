#include "ivb_gtt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t ram[16384],saved[16384],data[4096],old[4096];
static unsigned checks;static bool deny_second;
static bool allow(void *ctx,uint64_t address,size_t bytes,bool write,uint8_t attr) {
    assert(ctx==&checks);assert(bytes && bytes<=4096);assert(attr==2 || attr==4 || attr==6);
    (void)address;(void)write;checks++;return !(deny_second && checks==2);
}
static uint32_t encode(uint64_t physical,unsigned bits) {
    /* Pinned original GEN6_GTT_ADDR_ENCODE, cast to its gtt_pte_t width. */
    return (uint32_t)(physical|((physical>>28)&0xff0))|bits|1;
}
int main(void) {
    struct ivb_gtt_address a;
    for(unsigned high=0;high<256;high++)for(unsigned attr=0;attr<16;attr+=2) {
        uint64_t physical=((uint64_t)high<<32)|0xabcde000;
        assert(ivb_gtt_decode(encode(physical,attr),4095,&a));
        assert(a.physical==physical+4095 && a.attributes==attr);
    }
    a=(struct ivb_gtt_address){0x1234,0xa5};
    assert(!ivb_gtt_decode(0xfffffffe,0,&a) && a.physical==0x1234 && a.attributes==0xa5);
    assert(!ivb_gtt_decode(1,4096,&a) && a.physical==0x1234);
    assert(!ivb_gtt_decode(1,0,NULL));
    struct guest_memory mem={ram,sizeof ram};uint32_t ptes[2]={0x2003,0x1005};
    for(unsigned i=0;i<sizeof data;i++)data[i]=(uint8_t)(i*7);
    memset(ram,0,sizeof ram);checks=0;
    assert(ivb_gtt_transfer(&mem,ptes,2,4094,data,4096,true,allow,&checks));
    assert(checks==2 && !memcmp(ram+0x2ffe,data,2) && !memcmp(ram+0x1000,data+2,4094));
    memset(data,0,sizeof data);checks=0;
    assert(ivb_gtt_transfer(&mem,ptes,2,4094,data,4096,false,allow,&checks));
    for(unsigned i=0;i<sizeof data;i++)assert(data[i]==(uint8_t)(i*7));
    /* Every later-span failure preserves even the first span. */
    for(unsigned failure=0;failure<3;failure++)for(unsigned write=0;write<2;write++) {
        ptes[1]=failure==0?0:failure==1?0xfffffff3:0x1005;
        deny_second=failure==2;checks=0;
        memcpy(saved,ram,sizeof ram);memcpy(old,data,sizeof data);
        assert(!ivb_gtt_transfer(&mem,ptes,2,4094,data,4096,write,allow,&checks));
        assert(!memcmp(saved,ram,sizeof ram) && !memcmp(old,data,sizeof data));
    }
    deny_second=false;ptes[0]=0x3007;ptes[1]=0x1005;
    assert(ivb_gtt_transfer(&mem,ptes,2,4095,data,1,true,allow,&checks));
    assert(ram[sizeof ram-1]==data[0]);
    assert(!ivb_gtt_transfer(&mem,ptes,2,8192,data,1,false,allow,&checks));
    assert(!ivb_gtt_transfer(&mem,ptes,2,8191,data,2,false,allow,&checks));
    assert(!ivb_gtt_transfer(&mem,ptes,2,UINT64_MAX,data,1,false,allow,&checks));
    assert(!ivb_gtt_transfer(&mem,ptes,2,0,data,0,false,allow,&checks));
    assert(!ivb_gtt_transfer(&mem,ptes,2,0,data,4097,false,allow,&checks));
    assert(!ivb_gtt_transfer(&mem,ptes,2,0,ram,1,false,allow,&checks));
    assert(!ivb_gtt_transfer(&mem,ptes,2,0,ptes,1,false,allow,&checks));
    assert(!ivb_gtt_transfer(&mem,(uint32_t *)ram,2,0,data,1,false,allow,&checks));
    assert(!ivb_gtt_transfer(&mem,ptes,2,0,data,1,false,NULL,NULL));
    assert(!ivb_gtt_transfer(NULL,ptes,2,0,data,1,false,allow,&checks));
    assert(!ivb_gtt_transfer(&mem,NULL,2,0,data,1,false,allow,&checks));
    assert(!ivb_gtt_transfer(&mem,ptes,0,0,data,1,false,allow,&checks));
    assert(!ivb_gtt_transfer(&mem,ptes,524289,0,data,1,false,allow,&checks));
    puts("Ivy Bridge 40-bit GGTT decode and protected linear RAM transfers passed");
}
