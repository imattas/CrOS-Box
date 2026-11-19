#ifndef AMD_GPU_MMHUB_H
#define AMD_GPU_MMHUB_H
#include "amd_gpu_gart.h"
/* MMHUB1.0 VMID-zero flat-table subset. Initial register values are unknown;
 * every required register must be explicitly written before translation.
 * Translation caching is owned by the backend; ENG0..17 VMID0 invalidation calls
 * its completion callback. No semaphore, fault interrupts/default pages,
 * deeper tables, other contexts or FB/AGP bypass are modeled. */
struct amd_gpu_mmhub {
    uint32_t registers[7];
    unsigned known;
    void *context;
    /* Owner must route the root address space and honor coherency attributes. */
    bool (*read_table)(void *,uint64_t,bool system,bool snooped,uint8_t[8]);
    void *invalidate_context;
    /* Complete all modeled VMID0 translations before returning true. False
     * must preserve backend state. No async requests are modeled here. */
    bool (*invalidate)(void *);
    uint32_t invalidate_ack_known; /* One VMID0 completion bit per engine. */
};
bool amd_gpu_mmhub_init(struct amd_gpu_mmhub *,void *,bool (*)(void *,uint64_t,bool,bool,uint8_t[8]));
bool amd_gpu_mmhub_read(void *,uint32_t,uint32_t *);
bool amd_gpu_mmhub_write(void *,uint32_t,uint32_t);
/* Returns only requested known bits. Full ACK reads remain unsupported because
 * semaphore status is unknown. This is for internal masked SDMA polling. */
bool amd_gpu_mmhub_poll(void *,uint32_t,uint32_t mask,uint32_t *);
enum amd_gpu_gart_status amd_gpu_mmhub_translate(const struct amd_gpu_mmhub *,
    uint64_t,size_t,unsigned,struct amd_gpu_gart_translation *);
#endif
