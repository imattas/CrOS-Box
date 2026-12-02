#include "amd_stoney_dce.h"
#include <string.h>

/* dce_11_0_d.h register indices for DCP0. */
enum {
    REG_ENABLE       = 0x1a00 * 4,
    REG_CONTROL      = 0x1a01 * 4,
    REG_UPDATE       = 0x1a11 * 4,
    REG_SURFACE      = 0x1a04 * 4,
    REG_PITCH        = 0x1a06 * 4,
    REG_SURFACE_HIGH = 0x1a07 * 4,
    REG_INTERRUPT    = 0x1a17 * 4,
    REG_H_TOTAL      = 0x1b80 * 4,
    REG_H_BLANK      = 0x1b81 * 4,
    REG_H_SYNC_A     = 0x1b82 * 4,
    REG_V_TOTAL      = 0x1b87 * 4,
    REG_V_BLANK      = 0x1b8d * 4,
    REG_V_SYNC_A     = 0x1b8e * 4,
    REG_CRTC_CONTROL = 0x1b9c * 4,
    REG_CRTC_STATUS  = 0x1ba3 * 4,
    REG_MASTER_EN    = 0x1bc2 * 4,
    REG_HPD_STATUS0  = 0x1898 * 4,
    REG_HPD_CONTROL0 = 0x1899 * 4,
};

/* dce_11_0_sh_mask.h masks. */
enum {
    ENABLE_MASK = 0x00000003U, /* GRPH_ENABLE and KEYER_ALPHA_SEL */
    SURFACE_MASK = 0xffffff01U,
    PITCH_MASK = 0x00007fffU,
    SURFACE_HIGH_MASK = 0x000000ffU,
    INTERRUPT_MASK = 0x00000001U,
    TIMING_PAIR_MASK = 0x3fff3fffU,
    TOTAL_MASK = 0x00003fffU,
    CRTC_CONTROL_MASK = 0x00000001U,
    MASTER_EN_MASK = 0x00000001U,
    GRPH_UPDATE_MASK = 0x1111010fU,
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

static bool hpd_register(uint32_t offset, unsigned *index, bool *control)
{
    if (offset < REG_HPD_STATUS0 || offset > (0x18c1U * 4U)) return false;
    uint32_t dword = offset / 4U;
    unsigned n = (unsigned)((dword - 0x1898U) / 8U);
    unsigned within = (unsigned)((dword - 0x1898U) % 8U);
    if (n >= 6 || (within != 0 && within != 1)) return false;
    *index = n;
    *control = within == 1;
    return true;
}

bool amd_stoney_dce_read(const struct amd_stoney_dce *d, uint32_t offset,
                         unsigned size, uint32_t *value)
{
    if (!d || !value || !valid(size, offset)) return false;
    switch (offset) {
    case REG_ENABLE: *value=d->grph_enable; return true;
    case REG_CONTROL: *value=d->grph_control; return true;
    case REG_UPDATE: *value=d->grph_update; return true;
    case REG_SURFACE: *value=d->surface_address; return true;
    case REG_PITCH: *value=d->pitch; return true;
    case REG_SURFACE_HIGH: *value=d->surface_address_high; return true;
    case REG_INTERRUPT: *value=d->interrupt_control; return true;
    case REG_H_TOTAL: *value=d->h_total; return true;
    case REG_H_BLANK: *value=d->h_blank_start_end; return true;
    case REG_H_SYNC_A: *value=d->h_sync_a; return true;
    case REG_V_TOTAL: *value=d->v_total; return true;
    case REG_V_BLANK: *value=d->v_blank_start_end; return true;
    case REG_V_SYNC_A: *value=d->v_sync_a; return true;
    case REG_CRTC_CONTROL: *value=d->crtc_control; return true;
    case REG_CRTC_STATUS: *value=0; return true;
    case REG_MASTER_EN: *value=d->crtc_master_en; return true;
    default: break;
    }
    unsigned index; bool control;
    if (hpd_register(offset, &index, &control)) {
        *value = control ? d->hpd_control[index] : d->hpd_status[index];
        return true;
    }
    return false;
}

bool amd_stoney_dce_write(struct amd_stoney_dce *d, uint32_t offset,
                          unsigned size, uint32_t value)
{
    if (!d || !valid(size, offset)) return false;
    switch (offset) {
    case REG_ENABLE: d->grph_enable=value & ENABLE_MASK; return true;
    case REG_CONTROL: d->grph_control=value; return true;
    case REG_UPDATE: if (value & ~GRPH_UPDATE_MASK) return false; d->grph_update=value; return true;
    case REG_SURFACE: d->surface_address=(d->surface_address & ~SURFACE_MASK) |
                                      (value & SURFACE_MASK); return true;
    case REG_PITCH: d->pitch=value & PITCH_MASK; return true;
    case REG_SURFACE_HIGH: d->surface_address_high=value & SURFACE_HIGH_MASK; return true;
    case REG_INTERRUPT: d->interrupt_control=value & INTERRUPT_MASK; return true;
    case REG_H_TOTAL: d->h_total=value & TOTAL_MASK; return true;
    case REG_H_BLANK: d->h_blank_start_end=value & TIMING_PAIR_MASK; return true;
    case REG_H_SYNC_A: d->h_sync_a=value & TIMING_PAIR_MASK; return true;
    case REG_V_TOTAL: d->v_total=value & TOTAL_MASK; return true;
    case REG_V_BLANK: d->v_blank_start_end=value & TIMING_PAIR_MASK; return true;
    case REG_V_SYNC_A: d->v_sync_a=value & TIMING_PAIR_MASK; return true;
    case REG_CRTC_CONTROL: if (value & ~CRTC_CONTROL_MASK) return false; d->crtc_control=value; return true;
    case REG_MASTER_EN: if (value & ~MASTER_EN_MASK) return false; d->crtc_master_en=value; return true;
    default: break;
    }
    unsigned index; bool control;
    if (hpd_register(offset, &index, &control)) {
        if (!control) return false;
        d->hpd_control[index] = value & HPD_CONTROL_STATE_MASK;
        if (value & 0x00000001U) d->hpd_status[index] &= ~0x00000001U;
        if (value & 0x00100000U) d->hpd_status[index] &= ~0x00000100U;
        return true;
    }
    return false;
}
