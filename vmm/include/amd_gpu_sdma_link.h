#ifndef CROS_BOX_AMD_GPU_SDMA_LINK_H
#define CROS_BOX_AMD_GPU_SDMA_LINK_H
#include "amd_gpu_apertures.h"
#include "amd_sdma_queue.h"
#include "amd_gpu_mmhub.h"

/* Borrow initialized, stationary objects for the lifetime of the binding.
 * No register reset values, PCI identity, memory map or hardware profile are
 * supplied here. The queue backend must implement the same GPU memory visible
 * to the owner. Zero-initialize the link; bind each queue/aperture pair once
 * before use. No hot detach/reset is modeled. */
struct amd_gpu_sdma_link {
    struct amd_gpu_apertures *apertures;
    struct amd_sdma_queue *queue;
    struct amd_gpu_mmhub *mmhub;
};
bool amd_gpu_sdma_link_bind(struct amd_gpu_sdma_link *,struct amd_gpu_apertures *,
                            struct amd_sdma_queue *);
/* Optional stationary MMHUB backend, attached before scheduling work. The owner
 * must also use it in the queue memory backend; binding cannot invent a map.
 * Grants root-stream SRBM writes and polling reads to MMHUB only, never
 * queue/NBIO registers.
 * Existing executor register handlers are rejected rather than replaced. */
bool amd_gpu_sdma_link_bind_mmhub(struct amd_gpu_sdma_link *,struct amd_gpu_mmhub *);
/* Explicit scheduler service. PCI bus mastering gates DMA, independently of
 * memory-space enable (which gates CPU BAR accesses in amd_gpu_apertures). */
enum amd_sdma_status amd_gpu_sdma_link_service(struct amd_gpu_sdma_link *,bool bus_master);
#endif
