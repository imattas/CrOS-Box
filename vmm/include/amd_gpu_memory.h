#ifndef AMD_GPU_MEMORY_H
#define AMD_GPU_MEMORY_H
#include "amd_gpu_mmhub.h"
struct amd_gpu_memory_space { uint8_t *data;uint64_t base;size_t bytes; };
/* Coherent, synchronous host backing for explicitly supplied GPU physical
 * VRAM and system-RAM windows. The owner must share these same bytes with CPU
 * mappings. No MMIO, data cache, IOMMU or timing model; only UC leaf mappings are
 * supported. Snoop requests use shared backing with no modeled GPU data cache.
 * Keep objects/backing stationary and serialize CPU, PTE and DMA access. */
struct amd_gpu_memory {
    struct amd_gpu_memory_space vram,system;
    struct amd_gpu_mmhub hub;
    bool cache_enabled,cache_valid;
    uint64_t cache_page;
    unsigned cache_access;
    uint32_t cache_registers[7];
    struct amd_gpu_gart_translation cache_translation;
};
bool amd_gpu_memory_init(struct amd_gpu_memory *,struct amd_gpu_memory_space,
                         struct amd_gpu_memory_space);
/* Optional one-entry functional translation cache, not measured hardware
 * geometry. Defaults off; toggling discards its entry. No data cache. */
void amd_gpu_memory_translation_cache(struct amd_gpu_memory *,bool enabled);
/* amd_sdma memory callbacks; each request must stay within one GPU page. */
bool amd_gpu_memory_read(void *,uint64_t,void *,size_t);
bool amd_gpu_memory_write(void *,uint64_t,const void *,size_t);
#endif
