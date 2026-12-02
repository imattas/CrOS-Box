#include "amd_stoney_sdma.h"
#include <string.h>

/* sdma_v3_0_sh_mask.h: TRAP_ENABLE bit 0, UTC_L1_ENABLE bit 1. */
#define STONEY_CNTL_MASK 0x3U
#define STONEY_CNTL_OFFSET (0x001cU * 4U)
#define STONEY_RB_CNTL_OFFSET (0x0080U * 4U)
#define STONEY_RB_RPTR_OFFSET (0x0083U * 4U)
#define STONEY_RB_WPTR_OFFSET (0x0085U * 4U)
#define STONEY_IB_CNTL_OFFSET (0x008aU * 4U)
#define STONEY_RB_CNTL_MASK 0x0f9f327fU
#define STONEY_IB_CNTL_MASK 0x000f0111U

bool amd_stoney_sdma_register_init(struct amd_stoney_sdma *s)
{
    if (!s) return false;
    memset(s, 0, sizeof *s);
    return true;
}

bool amd_stoney_sdma_register_read(const struct amd_stoney_sdma *s,
                                   uint32_t offset, unsigned size, uint32_t *v)
{
    if (!s || !v || size != 4) return false;
    switch (offset) {
    case STONEY_CNTL_OFFSET: *v=s->control; return true;
    case STONEY_RB_CNTL_OFFSET: *v=s->rb_control; return true;
    case STONEY_RB_RPTR_OFFSET: *v=s->rb_rptr; return true;
    case STONEY_RB_WPTR_OFFSET: *v=s->rb_wptr; return true;
    case STONEY_IB_CNTL_OFFSET: *v=s->ib_control; return true;
    default: return false;
    }
}

bool amd_stoney_sdma_register_write(struct amd_stoney_sdma *s,
                                    uint32_t offset, unsigned size, uint32_t v)
{
    if (!s || size != 4) return false;
    switch (offset) {
    case STONEY_CNTL_OFFSET:
        if (v & ~STONEY_CNTL_MASK) return false;
        s->control=v; return true;
    case STONEY_RB_CNTL_OFFSET:
        if (v & ~STONEY_RB_CNTL_MASK) return false;
        s->rb_control=v; return true;
    case STONEY_RB_RPTR_OFFSET: s->rb_rptr=v; return true;
    case STONEY_RB_WPTR_OFFSET: s->rb_wptr=v; return true;
    case STONEY_IB_CNTL_OFFSET:
        if (v & ~STONEY_IB_CNTL_MASK) return false;
        s->ib_control=v; return true;
    default: return false;
    }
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
