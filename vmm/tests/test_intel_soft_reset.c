#include "intel_soft_reset.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void put(struct intel_soft_reset *s,unsigned offset,uint32_t value){
    assert(intel_soft_reset_access(s,offset,4,true,&value));
}
static uint32_t get(struct intel_soft_reset *s,unsigned offset){
    uint32_t value=~0u;assert(intel_soft_reset_access(s,offset,4,false,&value));return value;
}
int main(void){
    struct intel_soft_reset s={0};uint16_t strap=0xbeef;
    assert(get(&s,0xf0)==0&&get(&s,0xf4)==0&&get(&s,0xf8)==0);
    assert(!intel_soft_reset_strap(&s,false,0,&strap)&&strap==0xbeef);
    assert(intel_soft_reset_strap(&s,true,0x1234,&strap)&&strap==0x1234);
    for(unsigned bit=0;bit<14;bit++){
        put(&s,0xf8,1u<<bit);put(&s,0xf4,1);
        assert(intel_soft_reset_strap(&s,false,0,&strap)&&strap==(1u<<bit));
    }
    put(&s,0xf8,0x2d95);put(&s,0xf0,1);
    put(&s,0xf0,0);put(&s,0xf4,0);put(&s,0xf8,0);
    assert(get(&s,0xf0)==1&&get(&s,0xf4)==1&&get(&s,0xf8)==0x2d95);
    intel_soft_reset_cf9(&s);
    assert(get(&s,0xf0)==0&&get(&s,0xf4)==1&&get(&s,0xf8)==0x2d95);
    assert(intel_soft_reset_strap(&s,false,0,&strap)&&strap==0x2d95);
    put(&s,0xf8,0x3fff);assert(get(&s,0xf8)==0x3fff);
    put(&s,0xf4,0);assert(intel_soft_reset_strap(&s,true,0x1234,&strap)&&strap==0x1234);
    struct intel_soft_reset before=s;uint32_t value=0x4000;
    assert(!intel_soft_reset_access(&s,0xf8,4,true,&value));
    value=2;assert(!intel_soft_reset_access(&s,0xf0,4,true,&value));
    assert(!intel_soft_reset_access(&s,0xf4,4,true,&value));
    assert(!intel_soft_reset_access(&s,0xf8,2,true,&value));
    assert(!intel_soft_reset_access(&s,0xf9,4,true,&value));
    assert(!memcmp(&s,&before,sizeof s)&&value==2);
    strap=0xbeef;assert(!intel_soft_reset_strap(&s,true,0x4000,&strap)&&strap==0xbeef);
    /* Only resume fields are cleared here; owner determines other domains. */
    put(&s,0xf4,1);put(&s,0xf0,1);intel_soft_reset_clear_resume_fields(&s);
    assert(get(&s,0xf0)==1&&get(&s,0xf4)==0&&get(&s,0xf8)==0);
    assert(!intel_soft_reset_strap(&s,false,0,&strap)&&strap==0xbeef);
    puts("Intel soft-reset selector, locks, CF9 retention and unknown-default rejection passed");return 0;
}
