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
 * Cursor, 3D, blob, context and malformed requests stop explicitly. GET_EDID
 * is accepted only after the device's EDID feature is negotiated and returns
 * the deterministic virtual-output block in the 1056-byte response defined by
 * the original Eve kernel. */
bool virtio_gpu_control(struct virtio_gpu_pci *,struct virtio_gpu_2d *,unsigned,
    const void *,size_t,uint32_t width,uint32_t height);
/* Cursorq (queue 1) adapter for original Eve's output-only 56-byte requests.
 * Publishes zero used bytes after applying the resource-core state change.
 * Supports UPDATE/MOVE without fences or contexts. MOVE ignores unused image
 * fields as specified. Caller has copied the request via pci_take and holds
 * the same serialization as controlq. False leaves work uncompleted.
 * WHP dispatches queue 1 here; presentation follows completed state changes. */
bool virtio_gpu_cursor_control(struct virtio_gpu_pci *,struct virtio_gpu_2d *,
    const void *,size_t);
#endif
