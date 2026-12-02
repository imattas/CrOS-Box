#include "amd_stoney_dce.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    struct amd_stoney_dce d; uint32_t v=0;
    const uint32_t en=0x1a00*4, surf=0x1a04*4, pitch=0x1a06*4,
                   high=0x1a07*4, irq=0x1a17*4,
                   hpd_status=0x1898*4, hpd_control=0x1899*4;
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
    assert(amd_stoney_dce_read(&d,hpd_status,4,&v) && v==0);
    assert(amd_stoney_dce_write(&d,hpd_control,4,0xffffffff) &&
           amd_stoney_dce_read(&d,hpd_control,4,&v) && v==0x01010100);
    assert(!amd_stoney_dce_write(&d,hpd_status,4,1));
    assert(!amd_stoney_dce_read(&d,hpd_control,2,&v));
    assert(amd_stoney_dce_write(&d,0x18a9*4,4,0x01010100) &&
           amd_stoney_dce_read(&d,0x18a9*4,4,&v) && v==0x01010100);
    assert(amd_stoney_dce_read(&d,0x18a8*4,4,&v) && v==0);
    assert(!amd_stoney_dce_read(&d,0x18c2*4,4,&v));
    assert(!amd_stoney_dce_read(&d,en+1,4,&v));
    assert(!amd_stoney_dce_read(&d,en,2,&v));
    assert(amd_stoney_dce_write(&d,0x1a01*4,4,0x81234567) &&
           amd_stoney_dce_read(&d,0x1a01*4,4,&v) && v==0x81234567);
    assert(amd_stoney_dce_write(&d,0x1a11*4,4,0x1111010f) &&
           amd_stoney_dce_read(&d,0x1a11*4,4,&v) && v==0x1111010f);
    assert(!amd_stoney_dce_write(&d,0x1a11*4,4,0x80000000));
    assert(amd_stoney_dce_write(&d,0x1b80*4,4,0xffffffff) &&
           amd_stoney_dce_read(&d,0x1b80*4,4,&v) && v==0x3fff);
    assert(amd_stoney_dce_write(&d,0x1b81*4,4,0xffffffff) &&
           amd_stoney_dce_read(&d,0x1b81*4,4,&v) && v==0x3fff3fff);
    assert(amd_stoney_dce_write(&d,0x1b9c*4,4,1) &&
           amd_stoney_dce_read(&d,0x1b9c*4,4,&v) && v==1);
    assert(amd_stoney_dce_write(&d,0x1bc2*4,4,1) &&
           amd_stoney_dce_read(&d,0x1bc2*4,4,&v) && v==1);
    assert(amd_stoney_dce_read(&d,0x1ba3*4,4,&v) && v==0);
    assert(!amd_stoney_dce_write(&d,0x1b9c*4,4,2));
    puts("Stoney DCE-v11 DCP0 surface and six-connector HPD state passed");
    return 0;
}
