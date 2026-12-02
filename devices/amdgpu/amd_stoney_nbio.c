#include "amd_stoney_nbio.h"
#include <string.h>

/* Generated nbio_6_1_offset.h, segment 2, expressed as byte offsets. */
enum {
    REG_STRAP0       = 0x000f * 4,
    REG_MEMSIZE      = 0x00c3 * 4,
    REG_INTERRUPT    = 0x00f1 * 4,
    REG_INTERRUPT2   = 0x00f2 * 4,
    REG_FB_ENABLE    = 0x00ff * 4,
    REG_SDMA0_DB     = 0x01d0 * 4,
    REG_SDMA1_DB     = 0x01d1 * 4,
    REG_IH_DB        = 0x01d2 * 4,
};

/* Masks from the generated nbio_6_1_sh_mask.h definitions. */
enum {
    INTERRUPT_WRITABLE = 0x000301fbU,
    DOORBELL_WRITABLE  = 0x001f0ffcU,
    FB_WRITABLE        = 0x00000003U,
};

static bool valid(unsigned size, uint32_t offset)
{
    return size == 4 && (offset & 3U) == 0;
}

bool amd_stoney_nbio_init(struct amd_stoney_nbio *d, uint32_t memory_size_mib)
{
    if (!d || memory_size_mib == 0)
        return false;
    memset(d, 0, sizeof *d);
    d->memory_size_mib = memory_size_mib;
    return true;
}

bool amd_stoney_nbio_read(const struct amd_stoney_nbio *d, uint32_t offset,
                          unsigned size, uint32_t *value)
{
    if (!d || !value || !valid(size, offset))
        return false;
    switch (offset) {
    case REG_MEMSIZE:    *value = d->memory_size_mib; return true;
    case REG_INTERRUPT:  *value = d->interrupt_cntl; return true;
    case REG_INTERRUPT2: *value = d->interrupt_cntl2; return true;
    case REG_FB_ENABLE:  *value = d->framebuffer_enable; return true;
    case REG_SDMA0_DB:   *value = d->sdma0_doorbell_range; return true;
    case REG_SDMA1_DB:   *value = d->sdma1_doorbell_range; return true;
    case REG_IH_DB:      *value = d->ih_doorbell_range; return true;
    case REG_STRAP0:
        /* The raw Gumboz/Stoney strap is board evidence, not a default. */
        return false;
    default:
        return false;
    }
}

bool amd_stoney_nbio_write(struct amd_stoney_nbio *d, uint32_t offset,
                           unsigned size, uint32_t value)
{
    if (!d || !valid(size, offset))
        return false;
    switch (offset) {
    case REG_INTERRUPT:
        d->interrupt_cntl = (d->interrupt_cntl & ~INTERRUPT_WRITABLE) |
                            (value & INTERRUPT_WRITABLE);
        return true;
    case REG_INTERRUPT2:
        d->interrupt_cntl2 = value;
        return true;
    case REG_FB_ENABLE:
        d->framebuffer_enable = value & FB_WRITABLE;
        return true;
    case REG_SDMA0_DB:
        d->sdma0_doorbell_range = (d->sdma0_doorbell_range & ~DOORBELL_WRITABLE) |
                                  (value & DOORBELL_WRITABLE);
        return true;
    case REG_SDMA1_DB:
        d->sdma1_doorbell_range = (d->sdma1_doorbell_range & ~DOORBELL_WRITABLE) |
                                  (value & DOORBELL_WRITABLE);
        return true;
    case REG_IH_DB:
        d->ih_doorbell_range = (d->ih_doorbell_range & ~DOORBELL_WRITABLE) |
                               (value & DOORBELL_WRITABLE);
        return true;
    case REG_MEMSIZE:
    case REG_STRAP0:
        return false;
    default:
        return false;
    }
}
