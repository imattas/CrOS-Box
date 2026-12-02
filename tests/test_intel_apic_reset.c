#include "intel_apic_reset.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void){
 struct intel_apic_reset a;intel_apic_reset_init(&a,7,true);uint64_t msr=0;
 assert(intel_apic_reset_msr(&a,0x1b,&msr)&&msr==0xfee00900);
 uint32_t value=0;
 assert(intel_apic_reset_read(&a,0xfee00020,&value,4)&&value==0x07000000);
 assert(intel_apic_reset_read(&a,0xfee00080,&value,4)&&value==0);
 assert(intel_apic_reset_read(&a,0xfee000f0,&value,4)&&value==0xff);
 struct intel_apic_reset before=a;
 const uint64_t bad[]={0xfee00021,0xfee00030,0xfee000b0,0xfee01000,0,UINT64_MAX};
 for(unsigned i=0;i<sizeof bad/sizeof *bad;i++){value=0xdeadbeef;assert(!intel_apic_reset_read(&a,bad[i],&value,4)&&value==0xdeadbeef);}
 for(unsigned n=0;n<9;n++)if(n!=4){value=0x12345678;assert(!intel_apic_reset_read(&a,0xfee00020,&value,n)&&value==0x12345678);}
 msr=0x12345678;assert(!intel_apic_reset_msr(&a,0x1c,&msr)&&msr==0x12345678);
 assert(!intel_apic_reset_msr(&a,0x1b,NULL));assert(!intel_apic_reset_read(&a,0xfee00020,NULL,4));
 assert(!memcmp(&a,&before,sizeof a));
 intel_apic_reset_init(&a,3,false);assert(intel_apic_reset_msr(&a,0x1b,&msr)&&msr==0xfee00800);
 assert(intel_apic_reset_read(&a,0xfee00020,&value,4)&&value==0x03000000);
 puts("Intel APIC reset BSP/AP identity, hardware/software enable and explicit bounds passed");
}
