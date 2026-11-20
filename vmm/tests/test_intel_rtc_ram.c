#include "intel_rtc_ram.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void out(struct intel_rtc_ram *r,unsigned p,unsigned v){
    uint32_t value=v;assert(intel_rtc_ram_io(r,p,1,true,&value));
}
static unsigned in(struct intel_rtc_ram *r,unsigned p){
    uint32_t value=0xdeadbeef;assert(intel_rtc_ram_io(r,p,1,false,&value));return value;
}
static void config(struct intel_rtc_ram *r,unsigned v){
    uint32_t value=v;assert(intel_rtc_ram_config(r,0x3400,4,true,&value));
}
static void reject(struct intel_rtc_ram *r,unsigned p,unsigned width,bool write,unsigned v){
    struct intel_rtc_ram before=*r;uint32_t value=v;
    assert(!intel_rtc_ram_io(r,p,width,write,&value));
    assert(!memcmp(r,&before,sizeof before));assert(value==v);
}
int main(void){
    struct intel_rtc_ram r={0};intel_rtc_ram_system_reset(&r);
    uint32_t v=99;assert(intel_rtc_ram_config(&r,0x3400,4,false,&v)&&v==0);
    /* No fabricated initial RAM contents; disabled upper ports alias lower. */
    out(&r,0x72,0x20);reject(&r,0x73,1,false,123);
    out(&r,0x73,0x91);assert(in(&r,0x71)==0x91&&in(&r,0x77)==0x91);
    config(&r,4);reject(&r,0x73,1,false,123); /* upper index not initialized */
    out(&r,0x76,0x20);reject(&r,0x77,1,false,123);
    out(&r,0x77,0x42);assert(in(&r,0x73)==0x42&&in(&r,0x75)==0x91);
    config(&r,0);assert(in(&r,0x73)==0x91);
    config(&r,4);assert(in(&r,0x73)==0x42);
    /* Entire user SRAM, including independent boundary bytes. */
    for(unsigned i=14;i<128;i++){out(&r,0x70,i|0x80);out(&r,0x71,i^0x55);}
    for(unsigned i=0;i<128;i++){out(&r,0x72,i);out(&r,0x73,i^0xaa);}
    for(unsigned i=14;i<128;i++){out(&r,0x74,i|0x80);assert(in(&r,0x75)==(i^0x55));}
    for(unsigned i=0;i<128;i++){out(&r,0x76,i);assert(in(&r,0x77)==(i^0xaa));}
    config(&r,0x0c); /* lower lock only */
    out(&r,0x70,0xb8);reject(&r,0x71,1,false,123);out(&r,0x71,0);
    out(&r,0x72,0x38);assert(in(&r,0x73)==(0x38^0xaa));
    config(&r,0x14); /* clearing lower lock must fail to unlock it */
    v=0;assert(intel_rtc_ram_config(&r,0x3400,4,false,&v)&&v==0x1c);
    for(unsigned i=0x38;i<=0x3f;i++){
        out(&r,0x70,i|0x80);out(&r,0x72,i);
        reject(&r,0x71,1,false,123);reject(&r,0x73,1,false,123);
        out(&r,0x71,0);out(&r,0x73,0);
    }
    config(&r,0); /* UE clears, locks do not; upper alias uses LOWER lock */
    out(&r,0x76,0xb8);reject(&r,0x77,1,false,123);out(&r,0x77,0);
    intel_rtc_ram_system_reset(&r);config(&r,4);
    for(unsigned i=14;i<128;i++){out(&r,0x70,i|0x80);assert(in(&r,0x71)==(i^0x55));}
    for(unsigned i=0;i<128;i++){out(&r,0x72,i);assert(in(&r,0x73)==(i^0xaa));}
    /* Timekeeping, uncertain index readback and invalid accesses stay explicit. */
    out(&r,0x70,0x80);reject(&r,0x71,1,false,123);reject(&r,0x71,1,true,123);
    reject(&r,0x70,1,false,123);reject(&r,0x74,1,false,123);
    reject(&r,0x72,1,true,128);reject(&r,0x71,2,true,123);reject(&r,0x78,1,true,123);
    struct intel_rtc_ram before=r;v=1;
    assert(!intel_rtc_ram_config(&r,0x3400,4,true,&v));
    assert(!intel_rtc_ram_config(&r,0x3401,4,true,&v));
    assert(!intel_rtc_ram_config(&r,0x3400,2,true,&v));
    assert(!memcmp(&r,&before,sizeof r));assert(v==1);
    puts("Intel RTC SRAM bank, alias, lock and reset tests passed");return 0;
}
