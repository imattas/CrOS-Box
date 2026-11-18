#ifndef CROS_BOX_FIRMWARE_MEMORY_H
#define CROS_BOX_FIRMWARE_MEMORY_H
#include "amd_mtrr.h"
#include <stddef.h>
/* Single CPU, low DRAM only, no enabled IORRs or TOM2. No MMIO fallback to RAM. */
struct firmware_memory { struct amd_mtrr mtrr; uint8_t *ram; size_t size; uint64_t top_mem; };
/* Diagnostic post-DRAM entry state, not PSP execution or hardware reset. */
bool firmware_memory_init(struct firmware_memory *,uint8_t *,size_t);
bool firmware_memory_read(void *,uint32_t,void *,size_t);
bool firmware_memory_write(void *,uint32_t,const void *,size_t);
bool firmware_memory_rdmsr(void *,uint32_t,uint64_t *);
bool firmware_memory_wrmsr(void *,uint32_t,uint64_t);
#endif
