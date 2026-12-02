#ifndef LINK_BOOT_SCRATCH_H
#define LINK_BOOT_SCRATCH_H
#include <stdbool.h>
#include <stdint.h>
/* Reset-fixture subset, not an enumeratable PCI bus. Zero initialization is
 * construction only, not a warm-reset or AHCI-reset operation.
 * Intel 326769-004 2.5.37: 00:00.0 DC SKPD, RW32 reset 0, Uncore.
 * Intel 326776-003 14.1.45: 00:1f.2 D0 SP, RW32 reset 0.
 * Unsupported selections/widths leave all state and output untouched. */
struct link_boot_scratch { uint32_t address, host, sata; };
static inline bool link_boot_scratch_io(struct link_boot_scratch *s,
        uint16_t port, unsigned width, bool write, uint32_t *value) {
    if (width != 4) return false;
    if (port == 0xcf8) {
        if (!write) { *value=s->address; return true; }
        if (*value != 0x800000dc && *value != 0x8000fad0) return false;
        s->address=*value; return true;
    }
    if (port != 0xcfc) return false;
    uint32_t *reg = s->address == 0x800000dc ? &s->host :
                    s->address == 0x8000fad0 ? &s->sata : 0;
    if (!reg) return false;
    if (write) *reg=*value; else *value=*reg;
    return true;
}
#endif
