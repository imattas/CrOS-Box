#include "amd_stoney_dce.h"
#include <string.h>

/* dce_11_0_d.h register indices for DCP0. */
enum {
    REG_ENABLE       = 0x1a00 * 4,
    REG_SURFACE      = 0x1a04 * 4,
    REG_PITCH        = 0x1a06 * 4,
    REG_SURFACE_HIGH = 0x1a07 * 4,
    REG_INTERRUPT    = 0x1a17 * 4,
    REG_HPD_STATUS   = 0x1898 * 4,
    REG_HPD_CONTROL  = 0x1899 * 4,
};

/* dce_11_0_sh_mask.h masks. */
enum {
    ENABLE_MASK = 0x00000003U, /* GRPH_ENABLE and KEYER_ALPHA_SEL */
    SURFACE_MASK = 0xffffff01U,
    PITCH_MASK = 0x00007fffU,
    SURFACE_HIGH_MASK = 0x000000ffU,
    INTERRUPT_MASK = 0x00000001U,
    HPD_CONTROL_STATE_MASK = 0x01010100U,
};

bool amd_stoney_dce_init(struct amd_stoney_dce *d)
{
    if (!d) return false;
    memset(d, 0, sizeof *d);
    return true;
}

static bool valid(unsigned size, uint32_t offset)
{ return size == 4 && !(offset & 3U); }

bool amd_stoney_dce_read(const struct amd_stoney_dce *d, uint32_t offset,
                         unsigned size, uint32_t *value)
{
    if (!d || !value || !valid(size, offset)) return false;
    switch (offset) {
    case REG_ENABLE: *value=d->grph_enable; return true;
    case REG_SURFACE: *value=d->surface_address; return true;
    case REG_PITCH: *value=d->pitch; return true;
    case REG_SURFACE_HIGH: *value=d->surface_address_high; return true;
    case REG_INTERRUPT: *value=d->interrupt_control; return true;
    case REG_HPD_STATUS: *value=d->hpd_status; return true;
    case REG_HPD_CONTROL: *value=d->hpd_control; return true;
    default: return false;
    }
}

bool amd_stoney_dce_write(struct amd_stoney_dce *d, uint32_t offset,
                          unsigned size, uint32_t value)
{
    if (!d || !valid(size, offset)) return false;
    switch (offset) {
    case REG_ENABLE: d->grph_enable=value & ENABLE_MASK; return true;
    case REG_SURFACE: d->surface_address=(d->surface_address & ~SURFACE_MASK) |
                                      (value & SURFACE_MASK); return true;
    case REG_PITCH: d->pitch=value & PITCH_MASK; return true;
    case REG_SURFACE_HIGH: d->surface_address_high=value & SURFACE_HIGH_MASK; return true;
    case REG_INTERRUPT: d->interrupt_control=value & INTERRUPT_MASK; return true;
    case REG_HPD_STATUS: return false;
    case REG_HPD_CONTROL:
        d->hpd_control = value & HPD_CONTROL_STATE_MASK;
        if (value & 0x00000001U) d->hpd_status &= ~0x00000001U;
        if (value & 0x00100000U) d->hpd_status &= ~0x00000100U;
        return true;
    default: return false;
    }
}
