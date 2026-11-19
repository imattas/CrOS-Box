#ifndef AMD_GPU_MMHUB_H
#define AMD_GPU_MMHUB_H
#include "amd_gpu_gart.h"
/* MMHUB1.0 VMID-zero flat-table subset. Initial register values are unknown;
 * every required register must be explicitly written before translation.
 * No TLB, invalidation ACK, fault interrupts/default pages,
 * deeper tables, other contexts or FB/AGP bypass are modeled. */
struct amd_gpu_mmhub {
    uint32_t registers[7];
    unsigned known;
    void *context;
    /* Owner must route the root address space and honor coherency attributes. */
    bool (*read_table)(void *,uint64_t,bool system,bool snooped,uint8_t[8]);
};
bool amd_gpu_mmhub_init(struct amd_gpu_mmhub *,void *,bool (*)(void *,uint64_t,bool,bool,uint8_t[8]));
bool amd_gpu_mmhub_read(void *,uint32_t,uint32_t *);
bool amd_gpu_mmhub_write(void *,uint32_t,uint32_t);
enum amd_gpu_gart_status amd_gpu_mmhub_translate(const struct amd_gpu_mmhub *,
    uint64_t,size_t,unsigned,struct amd_gpu_gart_translation *);
#endif
