#include "gen9_gtt.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned calls,deny;
static uint8_t ram[16384],saved[16384],data[4096],before[4096];
static bool allow(void *ctx,uint64_t address,size_t bytes,bool write) {
    assert(ctx==&calls && address<sizeof ram && bytes<=4096);
    (void)write;return ++calls!=deny;
}
int main(void) {
    uint64_t address=42;
    assert(gen9_gtt_decode(1,0,&address) && address==0);
    assert(gen9_gtt_decode(UINT64_MAX,4095,&address) && address==0x7fffffffffULL);
    for(unsigned bit=1;bit<64;bit++) {
        assert(gen9_gtt_decode(1ULL|(1ULL<<bit),17,&address));
        assert(address==((bit>=12 && bit<39?1ULL<<bit:0)|17));
    }
    address=42;
    assert(!gen9_gtt_decode(UINT64_MAX-1,0,&address) && address==42);
    assert(!gen9_gtt_decode(1,4096,&address) && address==42);
    assert(!gen9_gtt_decode(1,0,NULL));
    struct guest_memory m={ram,sizeof ram};
    uint64_t entries[2]={0x2001,0x1001};
    for(unsigned i=0;i<sizeof data;i++)data[i]=(uint8_t)(i*13+7);
    calls=0;deny=0;
    assert(gen9_gtt_transfer(&m,entries,2,4094,data,4096,true,allow,&calls));
    assert(calls==2 && !memcmp(ram+0x2ffe,data,2) && !memcmp(ram+0x1000,data+2,4094));
    memset(data,0,sizeof data);calls=0;
    assert(gen9_gtt_transfer(&m,entries,2,4094,data,4096,false,allow,&calls));
    for(unsigned i=0;i<sizeof data;i++)assert(data[i]==(uint8_t)(i*13+7));
    for(unsigned fail=0;fail<3;fail++)for(unsigned write=0;write<2;write++) {
        entries[1]=fail==0?0:fail==1?0x100000001ULL:0x1001;
        calls=0;deny=fail==2?2:0;
        memcpy(saved,ram,sizeof ram);memcpy(before,data,sizeof data);
        assert(!gen9_gtt_transfer(&m,entries,2,4094,data,4096,write,allow,&calls));
        assert(!memcmp(saved,ram,sizeof ram) && !memcmp(before,data,sizeof data));
    }
    deny=0;entries[0]=0x3001;entries[1]=0x1001;
    assert(gen9_gtt_transfer(&m,entries,2,4095,data,1,true,allow,&calls));
    assert(ram[16383]==data[0]);
    assert(!gen9_gtt_transfer(&m,entries,2,8191,data,2,false,allow,&calls));
    assert(!gen9_gtt_transfer(&m,entries,2,UINT64_MAX,data,1,false,allow,&calls));
    assert(!gen9_gtt_transfer(&m,entries,2,0,data,0,false,allow,&calls));
    assert(!gen9_gtt_transfer(&m,entries,2,0,data,4097,false,allow,&calls));
    assert(!gen9_gtt_transfer(&m,entries,0,0,data,1,false,allow,&calls));
    assert(!gen9_gtt_transfer(&m,entries,1048577,0,data,1,false,allow,&calls));
    assert(!gen9_gtt_transfer(NULL,entries,2,0,data,1,false,allow,&calls));
    assert(!gen9_gtt_transfer(&m,NULL,2,0,data,1,false,allow,&calls));
    assert(!gen9_gtt_transfer(&m,entries,2,0,NULL,1,false,allow,&calls));
    assert(!gen9_gtt_transfer(&m,entries,2,0,data,1,false,NULL,NULL));
    assert(!gen9_gtt_transfer(&m,entries,2,0,ram,1,false,allow,&calls));
    assert(!gen9_gtt_transfer(&m,entries,2,0,entries,1,false,allow,&calls));
    assert(!gen9_gtt_transfer(&m,(uint64_t *)ram,2,0,data,1,false,allow,&calls));
    assert(!gen9_gtt_transfer(&m,(uint64_t *)((uint8_t *)entries+1),1,0,data,1,false,allow,&calls));
    /* Ignored bits must not turn into DMA addresses or local-memory flags. */
    entries[0]=0xffffff8000003fffULL;
    assert(gen9_gtt_transfer(&m,entries,2,0,data,1,false,allow,&calls));
    assert(data[0]==ram[0x3000]);
    uint64_t *full=calloc(1048576,sizeof *full);
    assert(full);full[1048575]=0x2001;
    assert(gen9_gtt_transfer(&m,full,1048576,0xffffffffULL,data,1,true,allow,&calls));
    assert(ram[0x2fff]==data[0]);
    assert(!gen9_gtt_transfer(&m,full,1048576,0xffffffffULL,data,2,true,allow,&calls));
    assert(!gen9_gtt_transfer(&m,full,1048576,0x100000000ULL,data,1,true,allow,&calls));
    free(full);
    puts("Gen9 client GGTT translation and protected RAM transfer tests passed");
}
