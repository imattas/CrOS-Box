#include "amd_pstate.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    uint64_t limit=99,p0=99,ticks=99;
    assert(amd_pstate_read(0xc0010061,&limit) && limit==0);
    assert(amd_pstate_read(0xc0010064+(unsigned)(limit&7),&p0));
    assert(p0&(UINT64_C(1)<<63));
    unsigned fid=(unsigned)(p0&255),did=(unsigned)((p0>>8)&63);
    assert(fid>=0x10 && did==8 && (200u*fid)/did==1000);
    assert(amd_pstate_tsc_hz()==UINT64_C(1000000)*((200u*fid)/did));
    const uint32_t unsupported[]={0,0xc0010060,0xc0010062,0xc0010063,0xc0010065,0xc001006b,0xc001006c};
    for(unsigned i=0;i<sizeof unsupported/sizeof *unsupported;i++) {
        uint64_t value=0xabcdef;
        assert(!amd_pstate_read(unsupported[i],&value) && value==0xabcdef);
    }
    assert(!amd_pstate_read(0xc0010064,NULL));
    assert(amd_pstate_ticks(0,10000000,&ticks) && ticks==0);
    assert(amd_pstate_ticks(1,10000000,&ticks) && ticks==100);
    assert(amd_pstate_ticks(10000001,10000000,&ticks) && ticks==1000000100);
    assert(amd_pstate_ticks(1,3,&ticks) && ticks==333333333);
    assert(amd_pstate_ticks(2,3,&ticks) && ticks==666666666);
    assert(amd_pstate_ticks(3,3,&ticks) && ticks==1000000000);
    uint64_t previous=0;
    for(uint64_t counter=0;counter<10000;counter++) {
        assert(amd_pstate_ticks(counter,3579545,&ticks));
        assert(ticks==(counter*UINT64_C(1000000000))/3579545 && ticks>=previous);
        previous=ticks;
    }
    /* Architectural 64-bit TSC wrap, rather than signed overflow/failure. */
    assert(amd_pstate_ticks(UINT64_MAX,1,&ticks));
    assert(ticks==UINT64_MAX*UINT64_C(1000000000));
    ticks=99;
    assert(!amd_pstate_ticks(1,0,&ticks) && ticks==99);
    assert(!amd_pstate_ticks(1,UINT64_MAX,&ticks) && ticks==99);
    assert(!amd_pstate_ticks(1,1,NULL));
    puts("AMD fixed P0 timing profile and virtual TSC scaling tests passed");
}
