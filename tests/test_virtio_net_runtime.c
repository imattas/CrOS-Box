#include "../devices/virtio_net/virtio_net_runtime.h"

#include <assert.h>
#include <stdio.h>

int main(void) {
    assert(VIRTIO_NET_RUNTIME_IRQ == 5u);
    assert(virtio_net_runtime_bdf_matches(UINT32_C(0x80002800)));
    assert(virtio_net_runtime_bdf_matches(UINT32_C(0x80002810)));
    assert(!virtio_net_runtime_bdf_matches(UINT32_C(0x80002000)));
    assert(!virtio_net_runtime_bdf_matches(UINT32_C(0x80003000)));

    assert(virtio_net_runtime_place_valid(VIRTIO_NET_RUNTIME_BAR,
                                          VIRTIO_NET_RUNTIME_BAR_SIZE));
    assert(virtio_net_runtime_place_valid(VIRTIO_NET_RUNTIME_BAR + 8, 8));
    assert(!virtio_net_runtime_place_valid(VIRTIO_NET_RUNTIME_BAR - 1, 4));
    assert(!virtio_net_runtime_place_valid(VIRTIO_NET_RUNTIME_BAR,
                                           VIRTIO_NET_RUNTIME_BAR_SIZE + 1));
    assert(!virtio_net_runtime_place_valid(VIRTIO_NET_RUNTIME_BAR, 0));

    assert(virtio_net_runtime_overlaps(VIRTIO_NET_RUNTIME_BAR, 1));
    assert(virtio_net_runtime_overlaps(VIRTIO_NET_RUNTIME_BAR - 0x1000, 0x1001));
    assert(virtio_net_runtime_overlaps(VIRTIO_NET_RUNTIME_BAR + 0xfff, 2));
    assert(!virtio_net_runtime_overlaps(VIRTIO_NET_RUNTIME_BAR - 0x1000, 0x1000));
    assert(!virtio_net_runtime_overlaps(VIRTIO_NET_RUNTIME_BAR + 0x1000, 1));
    assert(!virtio_net_runtime_overlaps(UINT64_MAX - 2, 16));
    assert(!virtio_net_runtime_overlaps(VIRTIO_NET_RUNTIME_BAR, 0));

    puts("VirtIO-net runtime BDF/BAR profile tests passed");
    return 0;
}
