#include "amd_vfct.h"
#include <assert.h>
#include <string.h>

static void put16(unsigned char *p, unsigned v)
{ p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static void put32(unsigned char *p, unsigned v)
{ p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
  p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); }

static void checksum(unsigned char *p, unsigned n)
{
    unsigned sum = 0;
    p[9] = 0;
    for (unsigned i = 0; i < n; ++i) sum += p[i];
    p[9] = (unsigned char)(0u - sum);
}

static void image(unsigned char *p, unsigned bus, unsigned dev, unsigned fn,
                  unsigned vendor, unsigned device, unsigned len)
{
    put32(p + 0, bus); put32(p + 4, dev); put32(p + 8, fn);
    put16(p + 0x0c, vendor); put16(p + 0x0e, device);
    put32(p + 24, len);
    p[28] = 0x55; p[29] = 0xaa;
}

int main(void)
{
    unsigned char table[0x48 + 28 + 4 + 28 + 4] = {0};
    struct amd_vfct_image out;
    const unsigned length = sizeof(table);
    memcpy(table, "VFCT", 4); put32(table + 4, length); put32(table + 0x34, 0x48);
    image(table + 0x48, 0, 1, 0, 0x1002, 0x1234, 4);
    image(table + 0x48 + 32, 0, 2, 0, 0x1002, 0x98e4, 4);
    checksum(table, sizeof(table));
    assert(amd_vfct_find_image(table, sizeof(table), 0, 2, 0, 0x1002,
                               0x98e4, &out));
    assert(out.offset == 0x48 + 32 + 28 && out.length == 4);
    /* Firmware records use POST-time bus numbers; Linux accepts a bus
     * mismatch when device/function and PCI IDs still identify the GPU. */
    assert(amd_vfct_find_image(table, sizeof(table), 7, 2, 0, 0x1002,
                               0x98e4, &out));
    assert(out.bus == 0 && out.device == 2);
    assert(!amd_vfct_find_image(table, sizeof(table), 0, 2, 0, 0x8086,
                                0x98e4, &out));
    assert(!amd_vfct_find_image(table, sizeof(table), 0, 3, 0, 0x1002,
                                0x98e4, &out));
    assert(!amd_vfct_find_image(table, sizeof(table), 0, 2, 0, 0x1002,
                                0x98e4, NULL));
    {
        unsigned char bad[sizeof(table)];
        memcpy(bad, table, sizeof(bad)); bad[0] = 'X';
        assert(!amd_vfct_find_image(bad, sizeof(bad), 0, 2, 0, 0x1002, 0x98e4, &out));
        memcpy(bad, table, sizeof(bad)); put32(bad + 4, 0x47);
        assert(!amd_vfct_find_image(bad, sizeof(bad), 0, 2, 0, 0x1002, 0x98e4, &out));
        memcpy(bad, table, sizeof(bad)); put32(bad + 4, sizeof(bad) + 1);
        assert(!amd_vfct_find_image(bad, sizeof(bad), 0, 2, 0, 0x1002, 0x98e4, &out));
        memcpy(bad, table, sizeof(bad)); put32(bad + 0x34, 0x47);
        assert(!amd_vfct_find_image(bad, sizeof(bad), 0, 2, 0, 0x1002, 0x98e4, &out));
        memcpy(bad, table, sizeof(bad)); bad[0x48 + 28] = 0;
        assert(!amd_vfct_find_image(bad, sizeof(bad), 0, 1, 0, 0x1002, 0x1234, &out));
        memcpy(bad, table, sizeof(bad)); put32(bad + 0x48 + 24, 0);
        assert(!amd_vfct_find_image(bad, sizeof(bad), 0, 1, 0, 0x1002, 0x1234, &out));
        memcpy(bad, table, sizeof(bad)); put32(bad + 0x48 + 24, sizeof(bad));
        assert(!amd_vfct_find_image(bad, sizeof(bad), 0, 1, 0, 0x1002, 0x1234, &out));
        memcpy(bad, table, sizeof(bad)); bad[9] ^= 1;
        assert(!amd_vfct_find_image(bad, sizeof(bad), 0, 1, 0, 0x1002, 0x1234, &out));
    }
    {
        unsigned char preferred[0x48 + 32 + 28 + 4] = {0};
        memcpy(preferred, "VFCT", 4); put32(preferred + 4, sizeof(preferred));
        put32(preferred + 0x34, 0x48);
        image(preferred + 0x48, 3, 2, 0, 0x1002, 0x98e4, 4);
        image(preferred + 0x48 + 32, 7, 2, 0, 0x1002, 0x98e4, 4);
        checksum(preferred, sizeof(preferred));
        assert(amd_vfct_find_image(preferred, sizeof(preferred), 7, 2, 0,
                                   0x1002, 0x98e4, &out));
        assert(out.bus == 7 && out.offset == 0x48 + 32 + 28);
    }
    assert(!amd_vfct_find_image(NULL, sizeof(table), 0, 0, 0, 0, 0, &out));
    assert(!amd_vfct_find_image(table, 0, 0, 0, 0, 0, 0, &out));
    return 0;
}
