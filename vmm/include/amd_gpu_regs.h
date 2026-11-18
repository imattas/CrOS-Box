#ifndef CROS_BOX_AMD_GPU_REGS_H
#define CROS_BOX_AMD_GPU_REGS_H
#include <stdbool.h>
#include <stdint.h>

/* Partial NBIO 7.0 access mechanism. Callback addresses are bytes, not dwords.
 * Callbacks implement actual registers and must leave state unchanged on false.
 * No hardware reset value for the index is asserted: access needs a prior write.
 * Direct and indirect accesses share the same backend. No register file fallback.
 */
struct amd_gpu_regs {
    uint32_t aperture_bytes,index;
    bool index_valid;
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
