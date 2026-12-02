#include "link_target_cpuid.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
    struct intel_apic_reset apic;intel_apic_reset_init(&apic,0,true);
    uint32_t out[4]={0};
    assert(link_target_cpuid(1,0,0,&apic,out));
    assert(out[0]==0x306a9 && out[1]==0x00100800 && out[2]==0x77bae3ff && out[3]==0xbfebfbff);
    uint32_t reference[4];memcpy(reference,out,sizeof out);
    /* Leaf 1 ignores input ECX, including the actual bootblock's 1Bh. */
    assert(link_target_cpuid(1,0x1b,0x204,&apic,out));assert(!memcmp(reference,out,sizeof out));
    assert(link_target_cpuid(1,UINT32_MAX,0,&apic,out));assert(!memcmp(reference,out,sizeof out));
    assert(!link_target_cpuid(0,0,0,&apic,out));assert(!memcmp(reference,out,sizeof out));
    assert(!link_target_cpuid(1,0,1u<<18,&apic,out));assert(!memcmp(reference,out,sizeof out));
    apic.id=1;assert(!link_target_cpuid(1,0,0,&apic,out));apic.id=0;
    apic.base^=1u<<11;assert(!link_target_cpuid(1,0,0,&apic,out));
    assert(!memcmp(reference,out,sizeof out));
    assert(!link_target_cpuid(1,0,0,NULL,out));
    assert(!link_target_cpuid(1,0,0,&apic,NULL));
    puts("Link target leaf1 reset subset, subleaf independence and explicit rejection passed");return 0;
}
