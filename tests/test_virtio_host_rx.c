#include "../devices/net/virtio_host_rx.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

struct fixture {
    unsigned calls;
    enum virtio_net_result result;
    uint8_t delivered[ETHERNET_RX_MAX_FRAME];
    size_t delivered_length;
};

static enum virtio_net_result deliver(void *context, const uint8_t *frame,
                                      size_t length) {
    struct fixture *f = context;
    f->calls++;
    f->delivered_length = length;
    memcpy(f->delivered, frame, length);
    return f->result;
}

static void set_dst(uint8_t *frame, const uint8_t mac[6]) {
    memcpy(frame, mac, 6);
    memset(frame + 6, 0x22, 6);
    frame[12] = 0x08;
    frame[13] = 0x00;
}

static void test_fcs_and_destination_gate(void) {
    static const uint8_t own[6] = {2,0,0,0,0,1};
    static const uint8_t other[6] = {2,0,0,0,0,2};
    struct ethernet_rx_filter filter;
    struct virtio_host_rx rx;
    struct fixture f = {0};
    uint8_t frame[64] = {0};
    assert(ethernet_rx_filter_init(&filter, own));
    assert(virtio_host_rx_init(&rx, &filter, deliver, &f));
    set_dst(frame, own);

    struct e1000_host_frame meta = {sizeof frame, E1000_HOST_FCS_UNKNOWN};
    assert(virtio_host_rx_submit(&rx, &meta, frame, sizeof frame) ==
           VIRTIO_HOST_RX_REJECTED_FCS);
    meta.fcs_state = E1000_HOST_FCS_PRESENT;
    assert(virtio_host_rx_submit(&rx, &meta, frame, sizeof frame) ==
           VIRTIO_HOST_RX_REJECTED_FCS);
    assert(!virtio_host_rx_has_pending(&rx) && f.calls == 0);

    meta.fcs_state = E1000_HOST_FCS_ABSENT;
    meta.length--;
    assert(virtio_host_rx_submit(&rx, &meta, frame, sizeof frame) ==
           VIRTIO_HOST_RX_INVALID);
    meta.length = sizeof frame;
    set_dst(frame, other);
    assert(virtio_host_rx_submit(&rx, &meta, frame, sizeof frame) ==
           VIRTIO_HOST_RX_DROPPED_DESTINATION);
    assert(!virtio_host_rx_has_pending(&rx) && f.calls == 0);
}

static void test_one_frame_backpressure_and_retry(void) {
    static const uint8_t own[6] = {2,0,0,0,0,1};
    struct ethernet_rx_filter filter;
    struct virtio_host_rx rx;
    struct fixture f = {.result = VIRTIO_NET_NO_RX_BUFFER};
    uint8_t frame[ETHERNET_RX_MAX_FRAME];
    for (size_t i = 0; i < sizeof frame; ++i) frame[i] = (uint8_t)(i * 29u);
    set_dst(frame, own);
    assert(ethernet_rx_filter_init(&filter, own));
    assert(virtio_host_rx_init(&rx, &filter, deliver, &f));

    struct e1000_host_frame meta = {sizeof frame, E1000_HOST_FCS_ABSENT};
    assert(virtio_host_rx_submit(&rx, &meta, frame, sizeof frame) ==
           VIRTIO_HOST_RX_QUEUED);
    assert(virtio_host_rx_has_pending(&rx));
    assert(virtio_host_rx_pending_length(&rx) == sizeof frame);

    /* Stop polling the provider while the bounded slot is occupied. */
    assert(virtio_host_rx_submit(&rx, &meta, frame, sizeof frame) ==
           VIRTIO_HOST_RX_BUSY);
    assert(virtio_host_rx_deliver_pending(&rx) ==
           VIRTIO_HOST_RX_RETAINED_NO_BUFFER);
    assert(virtio_host_rx_has_pending(&rx));
    assert(f.calls == 1 && f.delivered_length == sizeof frame &&
           memcmp(f.delivered, frame, sizeof frame) == 0);

    f.result = VIRTIO_NET_OK;
    assert(virtio_host_rx_deliver_pending(&rx) == VIRTIO_HOST_RX_DELIVERED);
    assert(!virtio_host_rx_has_pending(&rx));
    assert(virtio_host_rx_pending_length(&rx) == 0);
    assert(f.calls == 2 && memcmp(f.delivered, frame, sizeof frame) == 0);
    assert(virtio_host_rx_deliver_pending(&rx) == VIRTIO_HOST_RX_EMPTY);
    assert(f.calls == 2);
}

static void test_delivery_error_retains_for_owner_decision(void) {
    static const uint8_t own[6] = {2,0,0,0,0,1};
    struct ethernet_rx_filter filter;
    struct virtio_host_rx rx;
    struct fixture f = {.result = VIRTIO_NET_ERR_DMA};
    uint8_t frame[14] = {0};
    set_dst(frame, own);
    assert(ethernet_rx_filter_init(&filter, own));
    assert(virtio_host_rx_init(&rx, &filter, deliver, &f));
    struct e1000_host_frame meta = {sizeof frame, E1000_HOST_FCS_ABSENT};
    assert(virtio_host_rx_submit(&rx, &meta, frame, sizeof frame) ==
           VIRTIO_HOST_RX_QUEUED);
    assert(virtio_host_rx_deliver_pending(&rx) == VIRTIO_HOST_RX_RETAINED_ERROR);
    assert(virtio_host_rx_has_pending(&rx) && f.calls == 1);
}

int main(void) {
    test_fcs_and_destination_gate();
    test_one_frame_backpressure_and_retry();
    test_delivery_error_retains_for_owner_decision();
    puts("VirtIO host RX gate: FCS, filtering, bounded queue, backpressure and retry passed");
    return 0;
}
