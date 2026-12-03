#ifndef CROS_VIRTIO_NET_RUNTIME_H
#define CROS_VIRTIO_NET_RUNTIME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Separate from the display function (00:03.0), e1000 (00:04.0), and the
 * optional Link AHCI aperture. Keep this probe absent unless explicitly
 * enabled by the Windows runtime flag. */
#define VIRTIO_NET_RUNTIME_BDF       UINT32_C(0x80002800)
#define VIRTIO_NET_RUNTIME_BDF_MASK  UINT32_C(0x80ffff00)
#define VIRTIO_NET_RUNTIME_BAR       UINT64_C(0xd2200000)
#define VIRTIO_NET_RUNTIME_BAR_SIZE  UINT64_C(0x1000)
#define VIRTIO_NET_RUNTIME_IRQ       5u

static inline bool virtio_net_runtime_bdf_matches(uint32_t address) {
    return (address & VIRTIO_NET_RUNTIME_BDF_MASK) == VIRTIO_NET_RUNTIME_BDF;
}

static inline bool virtio_net_runtime_place_valid(uint64_t address,
                                                   size_t length) {
    if (!length || address < VIRTIO_NET_RUNTIME_BAR) return false;
    uint64_t offset = address - VIRTIO_NET_RUNTIME_BAR;
    return offset <= VIRTIO_NET_RUNTIME_BAR_SIZE &&
           (uint64_t)length <= VIRTIO_NET_RUNTIME_BAR_SIZE - offset;
}

static inline bool virtio_net_runtime_overlaps(uint64_t address,
                                               uint64_t length) {
    if (!length) return false;
    if (address <= VIRTIO_NET_RUNTIME_BAR)
        return VIRTIO_NET_RUNTIME_BAR - address < length;
    return address - VIRTIO_NET_RUNTIME_BAR < VIRTIO_NET_RUNTIME_BAR_SIZE;
}

#endif
