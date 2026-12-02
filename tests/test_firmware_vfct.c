#include "crosvm.h"
#include "firmware.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void p16(uint8_t *p, uint16_t v) { memcpy(p, &v, sizeof v); }
static void p32(uint8_t *p, uint32_t v) { memcpy(p, &v, sizeof v); }
static uint32_t r32(const uint8_t *p) { uint32_t v; memcpy(&v, p, sizeof v); return v; }
static unsigned sum8(const uint8_t *p, size_t n) {
    unsigned sum = 0; while (n--) sum += *p++; return sum & 0xff;
}

static void option_rom(uint8_t rom[512]) {
    memset(rom, 0, 512);
    rom[0] = 0x55; rom[1] = 0xaa; rom[2] = 1;
    p16(rom + 0x18, 0x20);
    memcpy(rom + 0x20, "PCIR", 4);
    p16(rom + 0x24, 0x1002); p16(rom + 0x26, 0x98e0);
    p16(rom + 0x2a, 0x18); p16(rom + 0x30, 1);
    rom[511] = (uint8_t)-sum8(rom, 511);
    assert(sum8(rom, 512) == 0);
}

static void verify_rsdt(struct guest_memory *m, const uint32_t *expected,
                        unsigned count) {
    const uint8_t *rsdt = m->data + 0xf1100;
    assert(!memcmp(rsdt, "RSDT", 4));
    assert(r32(rsdt + 4) == 36 + 4 * count);
    assert(sum8(rsdt, r32(rsdt + 4)) == 0);
    for (unsigned i = 0; i < count; ++i)
        assert(r32(rsdt + 36 + 4 * i) == expected[i]);
}

int main(void) {
    struct guest_memory m = { calloc(1, 2 * 1024 * 1024), 2 * 1024 * 1024 };
    assert(m.data && firmware_prepare(&m) == 0);
    uint8_t rom[512]; option_rom(rom);

    /* A documented coreboot-style VFCT record keys the VBIOS payload to the
     * enumerated endpoint. Its PCIR device ID may differ from the PCI ID. */
    assert(firmware_add_vfct(&m, rom, sizeof rom, 0, 1, 0, 0x1002, 0x98e4) == 0);
    const uint8_t *vfct = m.data + 0xe0000;
    assert(!memcmp(vfct, "VFCT", 4));
    assert(r32(vfct + 4) == 0x48 + 0x1c + sizeof rom);
    assert(sum8(vfct, r32(vfct + 4)) == 0);
    assert(r32(vfct + 0x34) == 0x48 && r32(vfct + 0x38) == 0);
    assert(r32(vfct + 0x48) == 0 && r32(vfct + 0x4c) == 1 && r32(vfct + 0x50) == 0);
    assert((vfct[0x54] | (vfct[0x55] << 8)) == 0x1002);
    assert((vfct[0x56] | (vfct[0x57] << 8)) == 0x98e4);
    assert(r32(vfct + 0x60) == sizeof rom);
    assert(!memcmp(vfct + 0x48 + 0x1c, rom, sizeof rom));
    const uint32_t vfct_rsdt[] = { 0xf1200, 0xe0000 };
    verify_rsdt(&m, vfct_rsdt, 2);

    /* Other firmware tables can be attached after VFCT without dropping it. */
    assert(firmware_add_ec_probe(&m) == 0);
    const uint32_t all_rsdt[] = { 0xf1200, 0xe0000, 0xf1500 };
    verify_rsdt(&m, all_rsdt, 3);

    /* Firmware table attachment works in either order. */
    assert(firmware_prepare(&m) == 0);
    assert(firmware_add_ec_probe(&m) == 0);
    assert(firmware_add_vfct(&m, rom, sizeof rom, 0, 1, 0, 0x1002, 0x98e4) == 0);
    const uint32_t reverse_rsdt[] = { 0xf1200, 0xf1500, 0xe0000 };
    verify_rsdt(&m, reverse_rsdt, 3);

    uint8_t saved[0x4000]; memcpy(saved, m.data + 0xf0000, sizeof saved);
    uint8_t saved_vfct[sizeof rom + 0x64];
    memcpy(saved_vfct, vfct, sizeof saved_vfct);
    assert(firmware_add_vfct(&m, rom, sizeof rom, 0, 1, 0, 0x1002, 0x98e4) < 0);
    assert(!memcmp(saved, m.data + 0xf0000, sizeof saved));
    assert(!memcmp(saved_vfct, vfct, sizeof saved_vfct));

    /* Reject malformed payloads and preserve all published state on failure. */
    assert(firmware_prepare(&m) == 0);
    memcpy(saved, m.data + 0xf0000, sizeof saved);
    uint8_t bad[512]; memcpy(bad, rom, sizeof bad); bad[0] = 0;
    assert(firmware_add_vfct(&m, bad, sizeof bad, 0, 1, 0, 0x1002, 0x98e4) < 0);
    assert(!memcmp(saved, m.data + 0xf0000, sizeof saved));
    /* A PCIR pointer near the end of the ROM must be rejected before any
     * fields beyond the allocation are read. */
    memcpy(bad, rom, sizeof bad); p16(bad + 0x18, 0x1fc);
    assert(firmware_add_vfct(&m, bad, sizeof bad, 0, 1, 0, 0x1002, 0x98e4) < 0);
    assert(!memcmp(saved, m.data + 0xf0000, sizeof saved));
    memcpy(bad, rom, sizeof bad); bad[511] ^= 1;
    assert(firmware_add_vfct(&m, bad, sizeof bad, 0, 1, 0, 0x1002, 0x98e4) < 0);
    assert(!memcmp(saved, m.data + 0xf0000, sizeof saved));

    /* A corrupt/full RSDT must not let an append overwrite the following FADT. */
    assert(firmware_prepare(&m) == 0);
    uint8_t *rsdt = m.data + 0xf1100;
    uint8_t *fadt = m.data + 0xf1200;
    uint8_t saved_fadt[116]; memcpy(saved_fadt, fadt, sizeof saved_fadt);
    memset(rsdt + 9, 0, 0xf7); memcpy(rsdt, "RSDT", 4);
    p32(rsdt + 4, 0x100); p32(rsdt + 36, 0xf1200);
    /* Deliberately malformed oversized RSDT with the expected first entry. */
    memcpy(saved, m.data + 0xf0000, sizeof saved);
    assert(firmware_add_ec_probe(&m) < 0);
    assert(!memcmp(saved_fadt, fadt, sizeof saved_fadt));
    assert(firmware_add_vfct(&m, rom, sizeof rom - 1, 0, 1, 0, 0x1002, 0x98e4) < 0);
    assert(firmware_add_vfct(&m, rom, sizeof rom, 0, 1, 0, 0x8086, 0x98e4) < 0);
    assert(firmware_add_vfct(&m, NULL, sizeof rom, 0, 1, 0, 0x1002, 0x98e4) < 0);
    struct guest_memory short_mem = {m.data, 0xf1120};
    assert(firmware_add_vfct(&short_mem, rom, sizeof rom, 0, 1, 0, 0x1002, 0x98e4) < 0);
    assert(!memcmp(saved, m.data + 0xf0000, sizeof saved));

    free(m.data);
    puts("VFCT payload publication, PCI identity, RSDT ordering, and rejection checks passed");
}
