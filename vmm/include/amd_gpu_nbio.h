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
    uint32_t doorbell_aperture,sdma0_doorbell_range;
    bool doorbell_known;
};
bool amd_gpu_nbio_init(struct amd_gpu_nbio *,void *,size_t,uint32_t,uint32_t);
bool amd_gpu_nbio_read(void *,uint32_t,uint32_t *);
bool amd_gpu_nbio_write(void *,uint32_t,uint32_t);
bool amd_gpu_nbio_fb_read(struct amd_gpu_nbio *,uint64_t,void *,size_t);
bool amd_gpu_nbio_fb_write(struct amd_gpu_nbio *,uint64_t,const void *,size_t);
/* Explicit initial profile, not inferred reset state. Supported routing is
 * limited to an SDMA0 range wholly within the first 4 KiB doorbell page. */
bool amd_gpu_nbio_init_doorbells(struct amd_gpu_nbio *,uint32_t aperture,uint32_t range);
bool amd_gpu_nbio_routes_sdma0(const struct amd_gpu_nbio *,uint64_t,size_t);
#endif
