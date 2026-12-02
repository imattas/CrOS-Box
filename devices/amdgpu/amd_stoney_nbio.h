#ifndef CROS_BOX_AMD_STONEY_NBIO_H
#define CROS_BOX_AMD_STONEY_NBIO_H

#include <stdbool.h>
#include <stdint.h>

/* NBIO v6.1 register model for the Stoney (1002:98e4) profile.
 * Offsets are byte offsets inside BAR2's NBIO segment-2 window.  The
 * board-dependent STRAP0 value is deliberately not synthesized. */
struct amd_stoney_nbio {
    uint32_t memory_size_mib;
    uint32_t interrupt_cntl;
    uint32_t interrupt_cntl2;
    uint32_t framebuffer_enable;
    uint32_t sdma0_doorbell_range;
    uint32_t sdma1_doorbell_range;
    uint32_t ih_doorbell_range;
};

bool amd_stoney_nbio_init(struct amd_stoney_nbio *, uint32_t memory_size_mib);
bool amd_stoney_nbio_read(const struct amd_stoney_nbio *, uint32_t byte_offset,
                          unsigned access_size, uint32_t *value);
bool amd_stoney_nbio_write(struct amd_stoney_nbio *, uint32_t byte_offset,
                           unsigned access_size, uint32_t value);

#endif
