#include "amd_stoney_sdma.h"
#include "amd_stoney_sdma_ih_bridge.h"
#include <string.h>

/* sdma_v3_0_sh_mask.h: TRAP_ENABLE bit 0, UTC_L1_ENABLE bit 1. */
#define STONEY_CNTL_MASK 0x3U
#define STONEY_CNTL_OFFSET (0x001cU * 4U)
#define STONEY_RB_CNTL_OFFSET (0x0080U * 4U)
#define STONEY_RB_BASE_OFFSET (0x0081U * 4U)
#define STONEY_RB_BASE_HI_OFFSET (0x0082U * 4U)
#define STONEY_RB_RPTR_OFFSET (0x0083U * 4U)
#define STONEY_RB_WPTR_OFFSET (0x0085U * 4U)
#define STONEY_RPTR_ADDR_HI_OFFSET (0x0088U * 4U)
#define STONEY_RPTR_ADDR_LO_OFFSET (0x0089U * 4U)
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
    case STONEY_RB_BASE_OFFSET: *v=s->rb_base; return true;
    case STONEY_RB_BASE_HI_OFFSET: *v=s->rb_base_hi; return true;
    case STONEY_RB_RPTR_OFFSET: *v=s->rb_rptr; return true;
    case STONEY_RB_WPTR_OFFSET: *v=s->rb_wptr; return true;
    case STONEY_RPTR_ADDR_HI_OFFSET: *v=s->rptr_addr_hi; return true;
    case STONEY_RPTR_ADDR_LO_OFFSET: *v=s->rptr_addr_lo; return true;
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
    case STONEY_RB_BASE_OFFSET: s->rb_base=v; return true;
    case STONEY_RB_BASE_HI_OFFSET: s->rb_base_hi=v; return true;
    case STONEY_RB_RPTR_OFFSET: s->rb_rptr=v; return true;
    case STONEY_RB_WPTR_OFFSET: s->rb_wptr=v; return true;
    case STONEY_RPTR_ADDR_HI_OFFSET: s->rptr_addr_hi=v; return true;
    case STONEY_RPTR_ADDR_LO_OFFSET:
        if (v & 3U) return false;
        s->rptr_addr_lo=v; return true;
    case STONEY_IB_CNTL_OFFSET:
        if (v & ~STONEY_IB_CNTL_MASK) return false;
        s->ib_control=v; return true;
    default: return false;
    }
}

enum amd_sdma_status amd_stoney_sdma_service(struct amd_stoney_sdma *s)
{
    if (!s || !s->executor.read || !s->executor.write) return AMD_SDMA_CONFIG;
    if (!(s->rb_control & 1U)) return AMD_SDMA_OK;
    unsigned size=(s->rb_control>>1)&0x3fU;
    if (size<6 || size>=62) return AMD_SDMA_CONFIG;
    s->ring.base=((uint64_t)s->rb_base<<8)|((uint64_t)s->rb_base_hi<<40);
    s->ring.bytes=UINT64_C(4)<<size;
    s->ring.rptr=s->rb_rptr>>2; s->ring.wptr=s->rb_wptr>>2;
    s->ring.writeback=((uint64_t)s->rptr_addr_hi<<32)|(s->rptr_addr_lo&UINT32_C(0xfffffffc));
    s->ring.writeback_enabled=(s->rb_control&0x1000U)!=0;
    if (!(s->control & 1U) && s->ring.wptr != s->ring.rptr) {
        uint32_t header = 0;
        uint64_t address = s->ring.base + (s->ring.rptr & (s->ring.bytes - 1));
        if (!s->executor.read(s->executor.context, address, &header, sizeof header))
            return AMD_SDMA_MEMORY;
        if (header == 6U) return AMD_SDMA_UNSUPPORTED;
    }
    enum amd_sdma_status result=amd_sdma_ring_run_policy(&s->executor,&s->ring,(s->ib_control&1U)!=0);
    s->rb_rptr=(uint32_t)(s->ring.rptr<<2);
    return result;
}

bool amd_stoney_sdma_init(struct amd_stoney_sdma *s, const struct amd_sdma *base)
{
    if (!s || !base || !base->read || !base->write || base->stopped)
        return false;
    memset(s, 0, sizeof *s);
    s->executor = *base;
    return true;
}

bool amd_stoney_sdma_attach_ih(struct amd_stoney_sdma *s,
                               struct amd_stoney_sdma_ih_bridge *bridge)
{
    if (!s || !bridge || !bridge->controller || !s->executor.read ||
        !s->executor.write)
        return false;
    s->executor.trap_context = bridge;
    s->executor.trap = amd_stoney_sdma_ih_bridge_trap;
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
