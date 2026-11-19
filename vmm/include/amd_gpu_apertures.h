#ifndef CROS_BOX_AMD_GPU_APERTURES_H
#define CROS_BOX_AMD_GPU_APERTURES_H
#include "amd_gpu_nbio.h"
#include "amd_gpu_regs.h"
#include "pci_memory_bar.h"

/* BAR0 framebuffer, BAR2 doorbells, BAR5 registers. This object is not copyable:
 * regs.context initially points at its embedded NBIO backend (an explicit
 * amd_gpu_sdma_link binding may replace it). The caller owns memory and
 * PCI command state. Profile values must come from evidence, not test fixtures.
 * No PCI identity/header is supplied. Doorbells reject by default; an explicitly
 * attached write handler must enforce NBIO aperture/range and engine ownership.
 */
struct amd_gpu_apertures {
    struct pci_memory_bar bars[3];
    struct amd_gpu_nbio nbio;
    struct amd_gpu_regs regs;
    void *doorbell_context;
    bool (*doorbell_write)(void *,uint64_t,const void *,size_t);
};
bool amd_gpu_apertures_init(struct amd_gpu_apertures *,void *,size_t,uint32_t,uint32_t,
                            const struct pci_memory_bar [3]);
bool amd_gpu_apertures_read(struct amd_gpu_apertures *,bool,uint64_t,void *,size_t);
bool amd_gpu_apertures_write(struct amd_gpu_apertures *,bool,uint64_t,const void *,size_t);
#endif
