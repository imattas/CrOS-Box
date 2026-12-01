#include "virtio_gpu_edid.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    uint8_t edid[128], saved[128];
    assert(!virtio_gpu_virtual_edid_1024x768(NULL));
    assert(virtio_gpu_virtual_edid_1024x768(edid));
    assert(edid[0]==0 && edid[1]==0xff && edid[7]==0);
    assert(edid[18]==1 && edid[19]==4 && edid[20]==0x80 && edid[21]==0x78 && edid[22]==0x0a);
    /* 1024x768 standard timing and 65 MHz detailed timing. */
    assert(edid[38]==0x61 && edid[39]==0x40);
    assert(edid[54]==0x64 && edid[55]==0x19);
    assert(edid[56]==0 && edid[57]==0x40 && edid[58]==0x14);
    assert(edid[59]==0 && edid[60]==0x26 && edid[61]==3);
    assert(edid[95]=='C' && edid[110]=='l');
    unsigned sum=0; for (unsigned i=0;i<128;i++) sum+=edid[i];
    assert((sum&0xff)==0);
    for (unsigned i=0;i<128;i++) saved[i]=edid[i];
    assert(virtio_gpu_virtual_edid_1024x768(edid));
    assert(!memcmp(edid,saved,sizeof edid));
    puts("VirtIO virtual-output EDID timing, identity and checksum passed");
    return 0;
}
