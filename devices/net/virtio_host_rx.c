#include "virtio_host_rx.h"

#include <string.h>

static bool overlap(uintptr_t a, size_t n, uintptr_t b, size_t m) {
    return n && m && (a <= b ? b - a < n : a - b < m);
}

static bool host_bytes_ok(const struct virtio_host_rx *rx,
                          const void *bytes, size_t length) {
    uintptr_t address = (uintptr_t)bytes;
    return bytes && length && length <= UINTPTR_MAX - address &&
        !overlap(address, length, (uintptr_t)rx, sizeof(*rx));
}

static bool copy_filter(struct ethernet_rx_filter *out,
                        const struct ethernet_rx_filter *in) {
    if (!in || in->multicast_count > ETHERNET_RX_MAX_MULTICAST ||
        !ethernet_rx_filter_init(out, in->mac)) return false;
    for (size_t i = 0; i < in->multicast_count; ++i)
        if (!ethernet_rx_filter_add_multicast(out, in->multicast[i]))
            return false;
    out->all_multicast = in->all_multicast;
    out->promiscuous = in->promiscuous;
    return true;
}

bool virtio_host_rx_init(struct virtio_host_rx *rx,
        const struct ethernet_rx_filter *filter,
        virtio_host_rx_deliver_fn deliver, void *context) {
    if (!rx || !filter || !deliver) return false;
    struct virtio_host_rx initialized = {0};
    if (!copy_filter(&initialized.filter, filter)) return false;
    initialized.deliver = deliver;
    initialized.context = context;
    *rx = initialized;
    return true;
}

bool virtio_host_rx_has_pending(const struct virtio_host_rx *rx) {
    return rx && rx->pending;
}

size_t virtio_host_rx_pending_length(const struct virtio_host_rx *rx) {
    return rx && rx->pending ? rx->length : 0;
}

enum virtio_host_rx_submit_result virtio_host_rx_submit(
        struct virtio_host_rx *rx, const struct e1000_host_frame *provider,
        const uint8_t *bytes, size_t length) {
    if (!rx || !provider || !bytes || !length || !rx->deliver ||
        !host_bytes_ok(rx, bytes, length) || provider->length != length)
        return VIRTIO_HOST_RX_INVALID;
    if (rx->pending) return VIRTIO_HOST_RX_BUSY;
    enum ethernet_fcs_provenance fcs;
    switch (provider->fcs_state) {
        case E1000_HOST_FCS_ABSENT: fcs = ETHERNET_FCS_ABSENT; break;
        case E1000_HOST_FCS_PRESENT: fcs = ETHERNET_FCS_PRESENT; break;
        case E1000_HOST_FCS_UNKNOWN: fcs = ETHERNET_FCS_UNKNOWN; break;
        default: return VIRTIO_HOST_RX_INVALID;
    }
    enum ethernet_rx_decision decision = ethernet_rx_filter_frame(
        &rx->filter, bytes, length, fcs);
    if (decision == ETHERNET_RX_REJECT_FCS)
        return VIRTIO_HOST_RX_REJECTED_FCS;
    if (decision == ETHERNET_RX_DROP_DESTINATION)
        return VIRTIO_HOST_RX_DROPPED_DESTINATION;
    if (decision == ETHERNET_RX_REJECT_FRAME)
        return VIRTIO_HOST_RX_INVALID;
    memcpy(rx->frame, bytes, length);
    rx->length = length;
    rx->pending = true;
    return VIRTIO_HOST_RX_QUEUED;
}

enum virtio_host_rx_deliver_result virtio_host_rx_deliver_pending(
        struct virtio_host_rx *rx) {
    if (!rx || !rx->deliver) return VIRTIO_HOST_RX_RETAINED_ERROR;
    if (!rx->pending) return VIRTIO_HOST_RX_EMPTY;
    enum virtio_net_result result = rx->deliver(rx->context, rx->frame,
                                                 rx->length);
    rx->last_result = result;
    if (result == VIRTIO_NET_OK) {
        rx->pending = false;
        rx->length = 0;
        return VIRTIO_HOST_RX_DELIVERED;
    }
    if (result == VIRTIO_NET_NO_RX_BUFFER)
        return VIRTIO_HOST_RX_RETAINED_NO_BUFFER;
    return VIRTIO_HOST_RX_RETAINED_ERROR;
}
