#ifndef CROS_VIRTIO_GPU_EDID_H
#define CROS_VIRTIO_GPU_EDID_H
#include <stdbool.h>
#include <stdint.h>

/* Build the deterministic EDID for CrOS-Box's explicitly virtual 1024x768
 * software output.  This is not a claim about a physical Chromebook panel.
 * The caller owns the 128-byte output buffer. */
bool virtio_gpu_virtual_edid_1024x768(uint8_t out[128]);

#endif
