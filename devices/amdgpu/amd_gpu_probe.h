#ifndef CROS_BOX_AMD_GPU_PROBE_H
#define CROS_BOX_AMD_GPU_PROBE_H
#include "amd_gpu_apertures.h"
#define AMD_GPU_PROBE_BYTES (16u*1024u*1024u)
/* Experimental, incomplete PCI function for collecting original-driver faults.
 * Revision 0 is this model's revision, not a physical Gumboz silicon assertion.
 * No strap value, IRQ, MSI, option ROM or ready/completion bits are fabricated.
 */
struct amd_gpu_probe { struct amd_gpu_apertures apertures;uint16_t command; };
bool amd_gpu_probe_init(struct amd_gpu_probe *,void *);
bool amd_gpu_probe_config_read(struct amd_gpu_probe *,unsigned,unsigned,uint32_t *);
bool amd_gpu_probe_config_write(struct amd_gpu_probe *,unsigned,unsigned,uint32_t);
bool amd_gpu_probe_contains(struct amd_gpu_probe *,uint64_t);
/* Host diagnostic reserves this whole window even while PCI decode is off. */
bool amd_gpu_probe_window_overlaps(uint64_t,uint64_t);
#endif
