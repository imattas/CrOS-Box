#ifndef CROS_BOX_AMD_STONEY_DCE_H
#define CROS_BOX_AMD_STONEY_DCE_H

#include <stdbool.h>
#include <stdint.h>

/* DCE-v11 DCP0 surface-control subset. Offsets are BAR0 byte offsets
 * (generated register dword index multiplied by four). This is state/control
 * infrastructure only; no panel/ATOMBIOS data or scanout is implied. */
struct amd_stoney_dce {
    uint32_t grph_enable;
    uint32_t grph_control;
    uint32_t grph_update;
    uint32_t surface_address;
    uint32_t pitch;
    uint32_t surface_address_high;
    uint32_t interrupt_control;
    uint32_t h_total, h_blank_start_end, h_sync_a;
    uint32_t v_total, v_blank_start_end, v_sync_a;
    uint32_t crtc_control, crtc_master_en;
    uint32_t hpd_status[6];
    uint32_t hpd_control[6];
};

bool amd_stoney_dce_init(struct amd_stoney_dce *);
bool amd_stoney_dce_read(const struct amd_stoney_dce *, uint32_t, unsigned,
                         uint32_t *);
bool amd_stoney_dce_write(struct amd_stoney_dce *, uint32_t, unsigned,
                          uint32_t);

#endif
