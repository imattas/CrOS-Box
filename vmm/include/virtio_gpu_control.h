#ifndef CROS_VIRTIO_GPU_CONTROL_H
#define CROS_VIRTIO_GPU_CONTROL_H
#include "virtio_gpu_pci.h"
#include "virtio_gpu_2d.h"
/* Synchronous basic 2D control commands only, VERSION_1 without optional GPU
 * features. Caller supplies a host-owned request copied by pci_take and holds
 * the transport/core/RAM serialization lock. A configured software output
 * supplies preferred width/height (1..4096); it is not a physical monitor/EDID.
 * Completion DMA is preflighted before effects. Fences echo only after apply.
 * False leaves the pending command uncompleted and must stop guest execution;
 * it does not synthesize a protocol error or ignore an unsupported command.
 * Cursor, 3D, EDID, blob, context and malformed requests stop explicitly. */
bool virtio_gpu_control(struct virtio_gpu_pci *,struct virtio_gpu_2d *,unsigned,
    const void *,size_t,uint32_t width,uint32_t height);
#endif
