#ifndef AMD_SDMA_QUEUE_H
#define AMD_SDMA_QUEUE_H
#include "amd_sdma_ring.h"
struct amd_sdma_queue {
    struct amd_sdma executor;
    struct amd_sdma_ring ring;
    uint32_t halt,control,ib_control;
};
/* Diagnostic initialization, not asserted physical reset values or microcode
 * execution. The caller supplies a VMID-0 memory backend. Initially halted and
 * disabled. A fault is not cleared by halt/enable toggles. */
bool amd_sdma_queue_init(struct amd_sdma_queue *,const struct amd_sdma *);
/* BAR5 byte addresses for the supported SDMA0 register subset, to be used as
 * amd_gpu_regs callbacks. Unknown registers/field bits reject. Configuration
 * address/RPTR writes require a halted or disabled queue; WPTR and IB-enable
 * controls may be updated while enabled. Active RB size/WB policy changes reject.
 * No execution occurs on register writes: owner must schedule service after
 * submitting a coherent pointer, with no concurrent register/memory producer. */
bool amd_sdma_queue_read(void *,uint32_t,uint32_t *);
bool amd_sdma_queue_write(void *,uint32_t,uint32_t);
enum amd_sdma_status amd_sdma_queue_service(struct amd_sdma_queue *);
#endif
