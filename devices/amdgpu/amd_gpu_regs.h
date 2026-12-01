#ifndef CROS_BOX_AMD_GPU_REGS_H
#define CROS_BOX_AMD_GPU_REGS_H
#include <stdbool.h>
#include <stdint.h>

/* Partial NBIO 7.0 access mechanism. Callback addresses are bytes, not dwords.
 * Callbacks implement actual registers and must leave state unchanged on false.
 * No hardware reset values for either index are asserted: each needs a prior write.
 * INDEX/DATA and INDEX2/DATA2 have independent selectors. MM_APER VRAM mode
 * and indirect access to the transport registers themselves are unsupported.
 * Direct and indirect accesses share the same backend. No register file fallback.
 */
struct amd_gpu_regs {
    uint32_t aperture_bytes,index;
    bool index_valid;
    uint32_t mm_index;
    bool mm_index_valid;
    void *context;
    bool (*read)(void *,uint32_t,uint32_t *);
    bool (*write)(void *,uint32_t,uint32_t);
};
bool amd_gpu_regs_init(struct amd_gpu_regs *,uint32_t,void *,
                       bool (*)(void *,uint32_t,uint32_t *),
                       bool (*)(void *,uint32_t,uint32_t));
void amd_gpu_regs_reset(struct amd_gpu_regs *);
bool amd_gpu_regs_read(struct amd_gpu_regs *,uint32_t,unsigned,uint32_t *);
bool amd_gpu_regs_write(struct amd_gpu_regs *,uint32_t,unsigned,uint32_t);
#endif
