#ifndef AMD_GPU_MEMORY_H
#define AMD_GPU_MEMORY_H
#include "amd_gpu_mmhub.h"
struct amd_gpu_memory_space { uint8_t *data;uint64_t base;size_t bytes; };
/* Coherent, synchronous host backing for explicitly supplied GPU physical
 * VRAM and system-RAM windows. The owner must share these same bytes with CPU
 * mappings. No MMIO, cache, IOMMU or timing model; only UC leaf mappings are
 * supported. Snoop requests use shared backing with no modeled GPU cache.
 * Keep objects/backing stationary and serialize CPU, PTE and DMA access. */
struct amd_gpu_memory {
    struct amd_gpu_memory_space vram,system;
    struct amd_gpu_mmhub hub;
};
bool amd_gpu_memory_init(struct amd_gpu_memory *,struct amd_gpu_memory_space,
                         struct amd_gpu_memory_space);
/* amd_sdma memory callbacks; each request must stay within one GPU page. */
bool amd_gpu_memory_read(void *,uint64_t,void *,size_t);
bool amd_gpu_memory_write(void *,uint64_t,const void *,size_t);
#endif
