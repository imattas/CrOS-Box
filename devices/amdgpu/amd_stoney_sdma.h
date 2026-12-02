#ifndef CROS_BOX_AMD_STONEY_SDMA_H
#define CROS_BOX_AMD_STONEY_SDMA_H

#include "amd_sdma.h"
#include "amd_sdma_ring.h"

/* Stoney selects sdma_v3_0.  The register offsets are intentionally kept out
 * of this host-side packet gate until the matching generated headers are
 * pinned; packet semantics and TRAP_ENABLE are source-backed. */
struct amd_stoney_sdma {
    struct amd_sdma executor;
    uint32_t control;
    uint32_t rb_control;
    uint32_t rb_base;
    uint32_t rb_base_hi;
    uint32_t rb_rptr;
    uint32_t rb_wptr;
    uint32_t rptr_addr_hi;
    uint32_t rptr_addr_lo;
    uint32_t ib_control;
    struct amd_sdma_ring ring;
};
struct amd_stoney_sdma_ih_bridge;

/* BAR0 register-only state used before a packet executor is attached. */
bool amd_stoney_sdma_register_init(struct amd_stoney_sdma *);
bool amd_stoney_sdma_register_read(const struct amd_stoney_sdma *, uint32_t,
                                   unsigned, uint32_t *);
bool amd_stoney_sdma_register_write(struct amd_stoney_sdma *, uint32_t,
                                    unsigned, uint32_t);
enum amd_sdma_status amd_stoney_sdma_service(struct amd_stoney_sdma *);

bool amd_stoney_sdma_init(struct amd_stoney_sdma *, const struct amd_sdma *);
/* Attach the separately modeled cz_ih legacy route to ring TRAP delivery. */
bool amd_stoney_sdma_attach_ih(struct amd_stoney_sdma *,
                               struct amd_stoney_sdma_ih_bridge *);
/* Only the documented SDMA0_CNTL TRAP_ENABLE and UTC_L1_ENABLE fields are
 * modeled here.  Other control bits are rejected without state changes. */
bool amd_stoney_sdma_control_read(const struct amd_stoney_sdma *, uint32_t *);
bool amd_stoney_sdma_control_write(struct amd_stoney_sdma *, uint32_t);
enum amd_sdma_status amd_stoney_sdma_execute(struct amd_stoney_sdma *,
                                             const void *, size_t, size_t *);

#endif
