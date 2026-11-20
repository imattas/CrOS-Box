#include "intel_rcba.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    struct intel_rcba r={0};uint32_t v=99,off=99;
    assert(intel_rcba_config(&r,4,false,&v) && v==0);
    assert(!intel_rcba_decode(&r,0,4,&off) && off==99);
    v=0xfed1c001;assert(intel_rcba_config(&r,4,true,&v));
    assert(intel_rcba_decode(&r,0xfed1f410,4,&off) && off==0x3410);
    assert(intel_rcba_decode(&r,0xfed1ffff,1,&off) && off==0x3fff);
    off=99;assert(!intel_rcba_decode(&r,0xfed1ffff,2,&off) && off==99);
    assert(!intel_rcba_decode(&r,0xfed1bfff,1,&off));
    assert(!intel_rcba_decode(&r,0xfed20000,1,&off));
    assert(!intel_rcba_decode(&r,0xfed1c000,0,&off));
    assert(!intel_rcba_decode(&r,0xfed1c000,SIZE_MAX,&off));
    v=0xfed1c003;assert(!intel_rcba_config(&r,4,true,&v) && r.value==0xfed1c001);
    v=0;assert(!intel_rcba_config(&r,1,true,&v) && r.value==0xfed1c001);
    v=99;assert(!intel_rcba_config(&r,2,false,&v) && v==99);
    v=0xfed20001;assert(intel_rcba_config(&r,4,true,&v));
    assert(!intel_rcba_decode(&r,0xfed1f410,4,&off));
    assert(intel_rcba_decode(&r,0xfed23410,4,&off) && off==0x3410);
    v=0xfed20000;assert(intel_rcba_config(&r,4,true,&v));
    assert(!intel_rcba_decode(&r,0xfed23410,4,&off));
    assert(intel_rcba_config(&r,4,false,&v) && v==0xfed20000);
    v=0xffffc001;assert(intel_rcba_config(&r,4,true,&v));
    assert(intel_rcba_decode(&r,0xffffffff,1,&off) && off==0x3fff);
    assert(!intel_rcba_decode(&r,0xffffffff,2,&off));
    puts("Intel RCBA configuration, gating, relocation and bounds passed");
}
