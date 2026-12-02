#include "link_boot_scratch.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    struct link_boot_scratch s = {0}; uint32_t v = 0;
    assert(!link_boot_scratch_io(&s,0xcfc,4,false,&v));
    v=0x800000dc; assert(link_boot_scratch_io(&s,0xcf8,4,true,&v));
    assert(link_boot_scratch_io(&s,0xcfc,4,false,&v) && v==0);
    v=0xdeadbeef; assert(link_boot_scratch_io(&s,0xcfc,4,true,&v));
    v=0x8000fad0; assert(link_boot_scratch_io(&s,0xcf8,4,true,&v));
    assert(link_boot_scratch_io(&s,0xcfc,4,false,&v) && v==0);
    v=0x87654321; assert(link_boot_scratch_io(&s,0xcfc,4,true,&v));
    v=0x800000dc; assert(link_boot_scratch_io(&s,0xcf8,4,true,&v));
    assert(link_boot_scratch_io(&s,0xcfc,4,false,&v) && v==0xdeadbeef);
    v=0x8000f8dc; assert(!link_boot_scratch_io(&s,0xcf8,4,true,&v));
    assert(s.address==0x800000dc && s.host==0xdeadbeef && s.sata==0x87654321);
    v=0; assert(!link_boot_scratch_io(&s,0xcfc,1,true,&v));
    assert(!link_boot_scratch_io(&s,0xcfd,4,true,&v));
    assert(s.host==0xdeadbeef);
    puts("Link boot scratchpad isolation, readback and explicit stops passed");
}
