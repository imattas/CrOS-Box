#ifndef CROS_BOX_FIRMWARE_RESUME_H
#define CROS_BOX_FIRMWARE_RESUME_H
#include "firmware_memory.h"
#include "x86_firmware.h"
/* Diagnostic lifecycle for currently modeled state, NOT a CC6 save-area layout
 * or a guest-visible implementation of S3_RESUME_EIP_MSR. Single quiesced CPU.
 * Referenced CPU/memory objects and RAM must outlive this object. */
struct firmware_resume {
    bool captured,suspended;
    struct x86_fw_cpu saved_cpu;
    struct amd_mtrr saved_mtrr;
    uint64_t saved_top_mem;
    struct x86_fw_cpu *cpu;
    struct firmware_memory *memory;
    uint8_t *ram;
    size_t ram_size;
};
/* Initializes only this snapshot object. Not a platform reset operation. */
void firmware_resume_init(struct firmware_resume *);
bool firmware_resume_capture(struct firmware_resume *,struct x86_fw_cpu *,struct firmware_memory *,uint64_t);
/* Caller stops guest execution first; flushes/invalidate cache before quiescence.
 * Does not perform ACPI, PSP, device, or physical power transitions. */
bool firmware_resume_suspend(struct firmware_resume *);
bool firmware_resume_restore(struct firmware_resume *);
#endif
