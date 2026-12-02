#include "amd_stoney_dce.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    struct amd_stoney_dce d; uint32_t v=0;
    const uint32_t en=0x1a00*4, surf=0x1a04*4, pitch=0x1a06*4,
                   high=0x1a07*4, irq=0x1a17*4;
    assert(amd_stoney_dce_init(&d));
    assert(amd_stoney_dce_write(&d,en,4,0xffffffff) &&
           amd_stoney_dce_read(&d,en,4,&v) && v==3);
    assert(amd_stoney_dce_write(&d,surf,4,0x123456ff) &&
           amd_stoney_dce_read(&d,surf,4,&v) && v==0x12345601);
    assert(amd_stoney_dce_write(&d,pitch,4,0xffffffff) &&
           amd_stoney_dce_read(&d,pitch,4,&v) && v==0x7fff);
    assert(amd_stoney_dce_write(&d,high,4,0x1234) &&
           amd_stoney_dce_read(&d,high,4,&v) && v==0x34);
    assert(amd_stoney_dce_write(&d,irq,4,0xffffffff) &&
           amd_stoney_dce_read(&d,irq,4,&v) && v==1);
    assert(!amd_stoney_dce_read(&d,en+1,4,&v));
    assert(!amd_stoney_dce_read(&d,en,2,&v));
    assert(!amd_stoney_dce_read(&d,0x1a01*4,4,&v));
    puts("Stoney DCE-v11 DCP0 surface-control state and bounds passed");
    return 0;
}
