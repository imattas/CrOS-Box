#ifndef CROS_BOX_AMD_GPU_NBIO_H
#define CROS_BOX_AMD_GPU_NBIO_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Partial NBIO 7.0 backend. The owner supplies actual memory, raw strap evidence
 * and an explicit initial FB_EN. These parameters are not inferred reset values.
 * It must keep memory alive for the device lifetime. No GPU page translation,
 * engine execution, cache, interrupts, or automatic hardware reset is modeled.
 */
struct amd_gpu_nbio {
    uint8_t *memory;
    size_t bytes;
    uint32_t strap0,fb_en;
    bool strap_known;
};
bool amd_gpu_nbio_init(struct amd_gpu_nbio *,void *,size_t,uint32_t,uint32_t);
bool amd_gpu_nbio_read(void *,uint32_t,uint32_t *);
bool amd_gpu_nbio_write(void *,uint32_t,uint32_t);
bool amd_gpu_nbio_fb_read(struct amd_gpu_nbio *,uint64_t,void *,size_t);
bool amd_gpu_nbio_fb_write(struct amd_gpu_nbio *,uint64_t,const void *,size_t);
#endif
