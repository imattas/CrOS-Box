#ifndef CROS_VIRTIO_HOST_RX_H
#define CROS_VIRTIO_HOST_RX_H

#include "../e1000/e1000_host_packet.h"
#include "ethernet_rx_filter.h"
#include "../virtio_net/virtio_net.h"

enum virtio_host_rx_submit_result {
    VIRTIO_HOST_RX_QUEUED = 0,
    VIRTIO_HOST_RX_DROPPED_DESTINATION,
    VIRTIO_HOST_RX_REJECTED_FCS,
    VIRTIO_HOST_RX_BUSY,
    VIRTIO_HOST_RX_INVALID
};

enum virtio_host_rx_deliver_result {
    VIRTIO_HOST_RX_EMPTY = 0,
    VIRTIO_HOST_RX_DELIVERED,
    VIRTIO_HOST_RX_RETAINED_NO_BUFFER,
    VIRTIO_HOST_RX_RETAINED_ERROR
};

typedef enum virtio_net_result (*virtio_host_rx_deliver_fn)(
    void *context, const uint8_t *frame, size_t length);

/* Bounded one-frame boundary between a packet provider and a VirtIO-net RX
 * owner. All calls are serialized. The supplied provider FCS provenance is
 * checked before a copy or guest callback. A successful queue operation
 * copies one complete no-FCS Ethernet frame; delivery failures retain it. */
struct virtio_host_rx {
    struct ethernet_rx_filter filter;
    virtio_host_rx_deliver_fn deliver;
    void *context;
    uint8_t frame[ETHERNET_RX_MAX_FRAME];
    size_t length;
    enum virtio_net_result last_result;
    bool pending;
};

bool virtio_host_rx_init(struct virtio_host_rx *,
    const struct ethernet_rx_filter *, virtio_host_rx_deliver_fn, void *);
bool virtio_host_rx_has_pending(const struct virtio_host_rx *);
size_t virtio_host_rx_pending_length(const struct virtio_host_rx *);
enum virtio_host_rx_submit_result virtio_host_rx_submit(
    struct virtio_host_rx *, const struct e1000_host_frame *,
    const uint8_t *bytes, size_t length);
enum virtio_host_rx_deliver_result virtio_host_rx_deliver_pending(
    struct virtio_host_rx *);

#endif
