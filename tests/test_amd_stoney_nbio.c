#include "amd_stoney_nbio.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    struct amd_stoney_nbio d;
    uint32_t v = 0;
    const uint32_t memsize = 0x00c3U * 4U;
    const uint32_t interrupt = 0x00f1U * 4U;
    const uint32_t interrupt2 = 0x00f2U * 4U;
    const uint32_t fb = 0x00ffU * 4U;
    const uint32_t sdma = 0x01d0U * 4U;
    const uint32_t sdma1 = 0x01d1U * 4U;
    const uint32_t ih = 0x01d2U * 4U;
    const uint32_t strap = 0x000fU * 4U;

    assert(amd_stoney_nbio_init(&d, 512));
    assert(amd_stoney_nbio_read(&d, memsize, 4, &v) && v == 512);
    assert(!amd_stoney_nbio_write(&d, memsize, 4, 1024));
    assert(!amd_stoney_nbio_read(&d, strap, 4, &v));
    assert(!amd_stoney_nbio_write(&d, strap, 4, 0));

    assert(amd_stoney_nbio_write(&d, fb, 4, 0xffffffff));
    assert(amd_stoney_nbio_read(&d, fb, 4, &v) && v == 3);
    assert(amd_stoney_nbio_write(&d, interrupt, 4, 0xffffffff));
    assert(amd_stoney_nbio_read(&d, interrupt, 4, &v) && v == 0x000301fbU);
    assert(amd_stoney_nbio_write(&d, interrupt2, 4, 0x12345678));
    assert(amd_stoney_nbio_read(&d, interrupt2, 4, &v) && v == 0x12345678);
    assert(amd_stoney_nbio_write(&d, sdma, 4, 0xffffffff));
    assert(amd_stoney_nbio_read(&d, sdma, 4, &v) && v == 0x001f0ffcU);
    assert(amd_stoney_nbio_write(&d, sdma1, 4, 0x00060020));
    assert(amd_stoney_nbio_read(&d, sdma1, 4, &v) && v == 0x00060020);
    assert(amd_stoney_nbio_write(&d, ih, 4, 0x00050010));
    assert(amd_stoney_nbio_read(&d, ih, 4, &v) && v == 0x00050010);
    assert(!amd_stoney_nbio_read(&d, fb + 1, 4, &v));
    assert(!amd_stoney_nbio_read(&d, fb, 2, &v));
    assert(!amd_stoney_nbio_read(&d, 0x1234, 4, &v));
    puts("Stoney NBIO v6.1 documented register state and explicit strap stop passed");
    return 0;
}
