#include "cpuid_osxsave.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    uint32_t out=0xdeadbeef;
    /* Explicit synthetic capability patterns, not a selected CPU identity. */
    for(unsigned bit=0;bit<32;bit++){
        if(bit==27)continue;
        uint32_t capabilities=(1u<<26)|(1u<<bit);
        assert(cpuid_osxsave_ecx(capabilities,0,&out)&&out==capabilities);
        assert(cpuid_osxsave_ecx(capabilities,1u<<18,&out)&&out==(capabilities|(1u<<27)));
        assert(cpuid_osxsave_ecx(capabilities,0,&out)&&out==capabilities);
    }
    assert(cpuid_osxsave_ecx(0,0,&out)&&out==0);
    out=0xdeadbeef;
    assert(!cpuid_osxsave_ecx(0,1u<<18,&out)&&out==0xdeadbeef);
    assert(!cpuid_osxsave_ecx((1u<<26)|(1u<<27),0,&out)&&out==0xdeadbeef);
    assert(!cpuid_osxsave_ecx(1u<<26,0,NULL));
    /* Only OSXSAVE is consumed; this helper is not a CR4 validator. */
    assert(cpuid_osxsave_ecx(1u<<26,UINT64_MAX,&out)&&out==((1u<<26)|(1u<<27)));
    puts("CPUID OSXSAVE dynamic state, capability separation and atomic rejection passed");return 0;
}
