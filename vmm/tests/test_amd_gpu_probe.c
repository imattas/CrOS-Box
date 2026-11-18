#include "amd_gpu_probe.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
int main(void) {
    uint8_t *memory=calloc(1,AMD_GPU_PROBE_BYTES);assert(memory);
    struct amd_gpu_probe d;assert(amd_gpu_probe_init(&d,memory));uint32_t v=99;
    /* Reservation is independent of memory-enable ordering. */
    assert(amd_gpu_probe_window_overlaps(0xd1000000,0x4000));
    assert(!amd_gpu_probe_window_overlaps(0xe0000000,0x4000));
    assert(!amd_gpu_probe_window_overlaps(0xbfffc000,0x4000));
    assert(amd_gpu_probe_window_overlaps(0xbfffffff,2));
    assert(amd_gpu_probe_config_read(&d,0,4,&v) && v==0x15d81002);
    assert(amd_gpu_probe_config_write(&d,0x10,4,0xffffffff));
    assert(amd_gpu_probe_config_read(&d,0x10,4,&v) && v==0xff00000c);
    assert(!amd_gpu_probe_config_write(&d,4,2,2));
    assert(amd_gpu_probe_config_write(&d,0x10,4,0xc0000000));
    assert(amd_gpu_probe_config_write(&d,4,2,6));
    assert(amd_gpu_probe_window_overlaps(0xd1000000,0x4000));
    assert(amd_gpu_probe_contains(&d,0xd10034bc));
    v=99;assert(!amd_gpu_apertures_read(&d.apertures,true,0xd10034bc,&v,4) && v==99);
    assert(!amd_gpu_probe_config_write(&d,0x24,4,0xe0000000));
    assert(amd_gpu_probe_config_read(&d,0x24,4,&v) && v==0xd1000000);
    assert(!amd_gpu_probe_config_write(&d,0x24,4,0xc0000000));
    assert(amd_gpu_probe_config_write(&d,4,2,0));
    assert(!amd_gpu_probe_contains(&d,0xd10034bc));
    free(memory);puts("AMD GPU probe configuration tests passed");return 0;
}
