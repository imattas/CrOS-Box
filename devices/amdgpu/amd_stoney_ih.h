#ifndef CROS_BOX_AMD_STONEY_IH_H
#define CROS_BOX_AMD_STONEY_IH_H
#include <stdbool.h>
#include <stdint.h>

struct amd_stoney_ih {
    uint32_t rb_control, rb_base, rb_rptr, rb_wptr;
    uint32_t wptr_addr_hi, wptr_addr_lo, control;
    uint16_t vmid_lut[16];
};
bool amd_stoney_ih_init(struct amd_stoney_ih *);
bool amd_stoney_ih_read(const struct amd_stoney_ih *, uint32_t, unsigned, uint32_t *);
bool amd_stoney_ih_write(struct amd_stoney_ih *, uint32_t, unsigned, uint32_t);
#endif
