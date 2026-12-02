#include "amd_stoney_sdma.h"
#include <string.h>

/* sdma_v3_0_sh_mask.h: TRAP_ENABLE bit 0, UTC_L1_ENABLE bit 1. */
#define STONEY_CNTL_MASK 0x3U
#define STONEY_CNTL_OFFSET (0x001cU * 4U)

bool amd_stoney_sdma_register_init(struct amd_stoney_sdma *s)
{
    if (!s) return false;
    memset(s, 0, sizeof *s);
    return true;
}

bool amd_stoney_sdma_register_read(const struct amd_stoney_sdma *s,
                                   uint32_t offset, unsigned size, uint32_t *v)
{
    if (!s || !v || size != 4 || offset != STONEY_CNTL_OFFSET) return false;
    *v = s->control;
    return true;
}

bool amd_stoney_sdma_register_write(struct amd_stoney_sdma *s,
                                    uint32_t offset, unsigned size, uint32_t v)
{
    if (!s || size != 4 || offset != STONEY_CNTL_OFFSET ||
        (v & ~STONEY_CNTL_MASK)) return false;
    s->control = v;
    return true;
}

bool amd_stoney_sdma_init(struct amd_stoney_sdma *s, const struct amd_sdma *base)
{
    if (!s || !base || !base->read || !base->write || base->stopped)
        return false;
    memset(s, 0, sizeof *s);
    s->executor = *base;
    return true;
}

bool amd_stoney_sdma_control_read(const struct amd_stoney_sdma *s, uint32_t *v)
{
    if (!s || !v)
        return false;
    *v = s->control;
    return true;
}

bool amd_stoney_sdma_control_write(struct amd_stoney_sdma *s, uint32_t v)
{
    if (!s || (v & ~STONEY_CNTL_MASK))
        return false;
    s->control = v;
    return true;
}

enum amd_sdma_status amd_stoney_sdma_execute(struct amd_stoney_sdma *s,
                                             const void *packets, size_t bytes,
                                             size_t *completed)
{
    if (!s)
        return AMD_SDMA_CONFIG;
    /* sdma_v3_0's trap IRQ is enabled by SDMA0_CNTL.TRAP_ENABLE.  Reject a
     * TRAP before invoking the generic executor when disabled, so a control
     * gate does not incorrectly latch the whole engine stopped. */
    if (!(s->control & 1U) && packets && bytes >= 4) {
        uint32_t header;
        memcpy(&header, packets, sizeof header);
        if (header == 6U) {
            if (completed) *completed = 0;
            return AMD_SDMA_UNSUPPORTED;
        }
    }
    return amd_sdma_execute(&s->executor, packets, bytes, completed);
}
