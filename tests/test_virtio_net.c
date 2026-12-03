#include "virtio_net.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define RAM_SIZE 65536u
#define QSIZE 2u
#define NET_HDR_SIZE 12u
#define RX_DESC 0x1000u
#define RX_AVAIL 0x1100u
#define RX_USED 0x1200u
#define TX_DESC 0x2000u
#define TX_AVAIL 0x2100u
#define TX_USED 0x2200u
#define TX_HDR 0x3000u
#define TX_FRAME 0x3100u
#define RX_FRAME 0x4000u

struct fixture {
    uint8_t ram[RAM_SIZE];
    struct guest_memory mem;
    struct virtio_net *dev;
    bool deny_data;
    unsigned sent;
    bool send_ok;
    bool link_up;
    uint8_t sent_frame[2048];
    size_t sent_length;
    unsigned queue_irqs;
    unsigned config_irqs;
    unsigned last_queue;
};

static void put_le(uint8_t *p, uint64_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i) p[i] = (uint8_t)(value >> (8 * i));
}

static uint64_t get_le(const uint8_t *p, unsigned width) {
    uint64_t value = 0;
    for (unsigned i = 0; i < width; ++i) value |= (uint64_t)p[i] << (8 * i);
    return value;
}

static bool allow_dma(void *ctx, uint64_t address, size_t length, bool write) {
    struct fixture *f = ctx;
    (void)write;
    return address <= f->mem.size && length <= f->mem.size - (size_t)address &&
        !(f->deny_data && address >= TX_FRAME && address < TX_FRAME + 256);
}

static bool backend_link(void *ctx) { return ((struct fixture *)ctx)->link_up; }

static bool backend_send(void *ctx, const uint8_t *frame, size_t length) {
    struct fixture *f = ctx;
    f->sent++;
    if (!f->send_ok || length > sizeof f->sent_frame) return false;
    memcpy(f->sent_frame, frame, length);
    f->sent_length = length;
    return true;
}

static void irq(void *ctx, unsigned queue, bool config_change) {
    struct fixture *f = ctx;
    if (config_change) f->config_irqs++;
    else { f->queue_irqs++; f->last_queue = queue; }
}

static void set_desc(struct fixture *f, uint32_t base, unsigned index,
                     uint64_t address, uint32_t length, uint16_t flags,
                     uint16_t next) {
    uint8_t *d = f->ram + base + 16 * index;
    put_le(d, address, 8);
    put_le(d + 8, length, 4);
    put_le(d + 12, flags, 2);
    put_le(d + 14, next, 2);
}

static void make_tx(struct fixture *f, unsigned slot, unsigned head,
                    uint32_t header_address, uint32_t frame_address,
                    const uint8_t *frame, size_t frame_length) {
    memset(f->ram + header_address, 0, NET_HDR_SIZE);
    set_desc(f, TX_DESC, head, header_address, NET_HDR_SIZE, 1, (uint16_t)(head ^ 1u));
    set_desc(f, TX_DESC, head ^ 1u, frame_address, (uint32_t)frame_length, 0, 0);
    memcpy(f->ram + frame_address, frame, frame_length);
    put_le(f->ram + TX_AVAIL + 4 + 2 * slot, head, 2);
}

static void fixture_init(struct fixture *f) {
    memset(f, 0, sizeof *f);
    f->mem.data = f->ram;
    f->mem.size = sizeof f->ram;
    f->send_ok = true;
    const uint8_t mac[6] = {0x02, 0x43, 0x52, 0x4f, 0x53, 0x01};
    f->dev = virtio_net_create(f->mem, allow_dma, f, irq, f, mac);
    assert(f->dev);
}

static void fixture_destroy(struct fixture *f) {
    virtio_net_destroy(f->dev);
    f->dev = NULL;
}

static void configure_queues(struct fixture *f) {
    assert(virtio_net_configure_queue(f->dev, 0, QSIZE, RX_DESC, RX_AVAIL, RX_USED));
    assert(virtio_net_configure_queue(f->dev, 1, QSIZE, TX_DESC, TX_AVAIL, TX_USED));
}

static void negotiate_and_link(struct fixture *f) {
    uint64_t features = VIRTIO_NET_F_VERSION_1 | VIRTIO_NET_F_MAC |
                        VIRTIO_NET_F_STATUS;
    assert(virtio_net_negotiate_features(f->dev, features));
    struct virtio_net_backend backend = {
        .context = f, .link_up = backend_link, .send = backend_send
    };
    assert(virtio_net_attach_backend(f->dev, &backend));
    f->link_up = true;
    assert(virtio_net_refresh_link(f->dev) == VIRTIO_NET_OK);
    assert(virtio_net_link_is_up(f->dev));
}

static void test_features_config_and_link_state(void) {
    struct fixture f;
    fixture_init(&f);
    uint64_t value = UINT64_MAX;
    assert(virtio_net_device_features(f.dev) ==
        (VIRTIO_NET_F_VERSION_1 | VIRTIO_NET_F_MAC | VIRTIO_NET_F_STATUS));
    assert(!virtio_net_negotiate_features(f.dev, VIRTIO_NET_F_MAC | VIRTIO_NET_F_STATUS));
    assert(!virtio_net_negotiate_features(f.dev, VIRTIO_NET_F_VERSION_1 |
        VIRTIO_NET_F_MAC | VIRTIO_NET_F_STATUS | (UINT64_C(1) << 31)));
    assert(virtio_net_negotiate_features(f.dev, VIRTIO_NET_F_VERSION_1 |
        VIRTIO_NET_F_MAC | VIRTIO_NET_F_STATUS));
    assert(!virtio_net_negotiate_features(f.dev, VIRTIO_NET_F_VERSION_1 |
        VIRTIO_NET_F_MAC | VIRTIO_NET_F_STATUS));
    assert(virtio_net_config_read(f.dev, 0, 4, &value));
    assert(value == UINT32_C(0x4f524302));
    assert(virtio_net_config_read(f.dev, 6, 2, &value) && value == 0);
    struct virtio_net_backend backend = {
        .context = &f, .link_up = backend_link, .send = backend_send
    };
    assert(virtio_net_attach_backend(f.dev, &backend));
    f.link_up = true;
    assert(virtio_net_refresh_link(f.dev) == VIRTIO_NET_OK);
    assert(virtio_net_config_read(f.dev, 6, 2, &value) && value == 1);
    assert(virtio_net_config_generation(f.dev) == 1);
    assert(f.config_irqs == 1);
    assert(virtio_net_refresh_link(f.dev) == VIRTIO_NET_OK);
    assert(virtio_net_config_generation(f.dev) == 1 && f.config_irqs == 1);
    assert(!virtio_net_config_read(f.dev, 7, 2, &value));
    assert(!virtio_net_config_read(f.dev, 0, 8, &value));
    fixture_destroy(&f);
}

static void test_config_status_field_is_absent_without_status_feature(void) {
    struct fixture f;
    fixture_init(&f);
    uint64_t value = 0;
    assert(virtio_net_negotiate_features(f.dev, VIRTIO_NET_F_VERSION_1));
    assert(virtio_net_config_read(f.dev, 0, 4, &value));
    assert(!virtio_net_config_read(f.dev, 6, 2, &value));
    assert(!virtio_net_configure_queue(f.dev, 0, 512, RX_DESC, RX_AVAIL, RX_USED));
    assert(!virtio_net_configure_queue(f.dev, 0, QSIZE, RAM_SIZE - 16, RX_AVAIL, RX_USED));
    fixture_destroy(&f);
}

static void test_tx_sends_payload_and_publishes_used_ring(void) {
    struct fixture f;
    fixture_init(&f);
    negotiate_and_link(&f);
    configure_queues(&f);
    const uint8_t frame[] = {0xff,0xff,0xff,0xff,0xff,0xff,0x02,0,0,0,0,1,0x08,0x00,0x45};
    make_tx(&f, 0, 0, TX_HDR, TX_FRAME, frame, sizeof frame);
    put_le(f.ram + TX_AVAIL + 2, 1, 2);
    assert(virtio_net_process_tx(f.dev) == VIRTIO_NET_OK);
    assert(f.sent == 1 && f.sent_length == sizeof frame);
    assert(memcmp(f.sent_frame, frame, sizeof frame) == 0);
    assert(get_le(f.ram + TX_USED + 2, 2) == 1);
    assert(get_le(f.ram + TX_USED + 4, 4) == 0);
    assert(get_le(f.ram + TX_USED + 8, 4) == 0);
    assert(f.queue_irqs == 1 && f.last_queue == 1);
    fixture_destroy(&f);
}

static void test_tx_requires_backend_and_link_and_does_not_consume(void) {
    struct fixture f;
    fixture_init(&f);
    assert(virtio_net_negotiate_features(f.dev, VIRTIO_NET_F_VERSION_1 |
        VIRTIO_NET_F_MAC | VIRTIO_NET_F_STATUS));
    configure_queues(&f);
    const uint8_t frame[14] = {0};
    make_tx(&f, 0, 0, TX_HDR, TX_FRAME, frame, sizeof frame);
    put_le(f.ram + TX_AVAIL + 2, 1, 2);
    assert(virtio_net_process_tx(f.dev) == VIRTIO_NET_NO_BACKEND);
    assert(get_le(f.ram + TX_USED + 2, 2) == 0 && f.sent == 0);
    struct virtio_net_backend backend = {
        .context = &f, .link_up = backend_link, .send = backend_send
    };
    assert(virtio_net_attach_backend(f.dev, &backend));
    assert(virtio_net_process_tx(f.dev) == VIRTIO_NET_LINK_DOWN);
    assert(get_le(f.ram + TX_USED + 2, 2) == 0 && f.sent == 0);
    f.link_up = true;
    assert(virtio_net_refresh_link(f.dev) == VIRTIO_NET_OK);
    assert(virtio_net_process_tx(f.dev) == VIRTIO_NET_OK);
    assert(f.sent == 1 && get_le(f.ram + TX_USED + 2, 2) == 1);
    fixture_destroy(&f);
}

static void test_rx_writes_header_frame_and_used_entry(void) {
    struct fixture f;
    fixture_init(&f);
    negotiate_and_link(&f);
    configure_queues(&f);
    set_desc(&f, RX_DESC, 0, RX_FRAME, 128, 2, 0);
    put_le(f.ram + RX_AVAIL + 4, 0, 2);
    put_le(f.ram + RX_AVAIL + 2, 1, 2);
    const uint8_t frame[] = {0x02,0,0,0,0,1,0x02,0,0,0,0,2,0x08,0x06,0xaa};
    assert(virtio_net_receive(f.dev, frame, sizeof frame) == VIRTIO_NET_OK);
    for (unsigned i = 0; i < 10; ++i) assert(f.ram[RX_FRAME+i] == 0);
    assert(get_le(f.ram + RX_FRAME + 10, 2) == 1); /* Modern num_buffers. */
    assert(memcmp(f.ram + RX_FRAME + NET_HDR_SIZE, frame, sizeof frame) == 0);
    assert(get_le(f.ram + RX_USED + 2, 2) == 1);
    assert(get_le(f.ram + RX_USED + 4, 4) == 0);
    assert(get_le(f.ram + RX_USED + 8, 4) == NET_HDR_SIZE + sizeof frame);
    assert(f.queue_irqs == 1 && f.last_queue == 0);
    fixture_destroy(&f);
}

static void test_rx_no_buffer_and_invalid_chain_do_not_publish(void) {
    struct fixture f;
    fixture_init(&f);
    negotiate_and_link(&f);
    configure_queues(&f);
    const uint8_t frame[14] = {0};
    assert(virtio_net_receive(f.dev, frame, sizeof frame) == VIRTIO_NET_NO_RX_BUFFER);
    set_desc(&f, RX_DESC, 0, RX_FRAME, 128, 0, 0); /* RX buffers must be device-writable. */
    put_le(f.ram + RX_AVAIL + 4, 0, 2);
    put_le(f.ram + RX_AVAIL + 2, 1, 2);
    assert(virtio_net_receive(f.dev, frame, sizeof frame) == VIRTIO_NET_ERR_DMA);
    assert(get_le(f.ram + RX_USED + 2, 2) == 0 && f.queue_irqs == 0);
    fixture_destroy(&f);
}

static void test_ring_wrap_irq_suppression_and_reset(void) {
    struct fixture f;
    fixture_init(&f);
    negotiate_and_link(&f);
    configure_queues(&f);
    const uint8_t frame[14] = {0};
    for (unsigned n = 0; n < 3; ++n) {
        unsigned head = n & 1u;
        unsigned slot = n & 1u;
        uint32_t hdr = TX_HDR + n * 0x20u;
        uint32_t payload = TX_FRAME + n * 0x20u;
        make_tx(&f, slot, head, hdr, payload, frame, sizeof frame);
        put_le(f.ram + TX_AVAIL + 2, n + 1, 2);
        if (n == 1) put_le(f.ram + TX_AVAIL, 1, 2); /* VRING_AVAIL_F_NO_INTERRUPT */
        if (n == 2) put_le(f.ram + TX_AVAIL, 0, 2);
        assert(virtio_net_process_tx(f.dev) == VIRTIO_NET_OK);
    }
    assert(get_le(f.ram + TX_USED + 2, 2) == 3);
    assert(get_le(f.ram + TX_USED + 4, 4) == 0);
    assert(get_le(f.ram + TX_USED + 12, 4) == 1);
    assert(f.queue_irqs == 2);
    assert(virtio_net_reset(f.dev));
    assert(!virtio_net_features_negotiated(f.dev));
    assert(!virtio_net_queue_configured(f.dev, 0));
    assert(!virtio_net_queue_configured(f.dev, 1));
    assert(virtio_net_link_is_up(f.dev)); /* Backend attachment is not transport state. */
    fixture_destroy(&f);
}

static void test_invalid_queue_overlap_dma_failure_and_backend_failure(void) {
    struct fixture f;
    fixture_init(&f);
    assert(!virtio_net_configure_queue(f.dev, 0, 3, RX_DESC, RX_AVAIL, RX_USED));
    assert(!virtio_net_configure_queue(f.dev, 0, QSIZE, RX_DESC+1, RX_AVAIL, RX_USED));
    assert(virtio_net_configure_queue(f.dev, 0, QSIZE, RX_DESC, RX_AVAIL, RX_USED));
    assert(!virtio_net_configure_queue(f.dev, 1, QSIZE, RX_DESC, 0x1800, 0x1900));
    assert(virtio_net_configure_queue(f.dev, 1, QSIZE, TX_DESC, TX_AVAIL, TX_USED));
    fixture_destroy(&f);

    fixture_init(&f);
    negotiate_and_link(&f);
    configure_queues(&f);
    const uint8_t frame[14] = {0};
    make_tx(&f, 0, 0, TX_HDR, TX_FRAME, frame, sizeof frame);
    put_le(f.ram + TX_AVAIL + 2, 1, 2);
    f.deny_data = true;
    assert(virtio_net_process_tx(f.dev) == VIRTIO_NET_ERR_DMA);
    assert(f.sent == 0 && get_le(f.ram + TX_USED + 2, 2) == 0);
    f.deny_data = false;
    assert(virtio_net_reset(f.dev));
    assert(virtio_net_negotiate_features(f.dev, VIRTIO_NET_F_VERSION_1 |
        VIRTIO_NET_F_MAC | VIRTIO_NET_F_STATUS));
    configure_queues(&f);
    make_tx(&f, 0, 0, TX_HDR, TX_FRAME, frame, sizeof frame);
    put_le(f.ram + TX_AVAIL + 2, 1, 2);
    f.send_ok = false;
    assert(virtio_net_process_tx(f.dev) == VIRTIO_NET_ERR_BACKEND);
    assert(get_le(f.ram + TX_USED + 2, 2) == 0);
    fixture_destroy(&f);
}

static void test_unsupported_tx_header_and_host_pointer_are_rejected(void) {
    struct fixture f;
    fixture_init(&f);
    negotiate_and_link(&f);
    configure_queues(&f);
    const uint8_t frame[14] = {0};
    make_tx(&f, 0, 0, TX_HDR, TX_FRAME, frame, sizeof frame);
    f.ram[TX_HDR] = 1; /* NEEDS_CSUM without a negotiated checksum feature. */
    put_le(f.ram + TX_AVAIL + 2, 1, 2);
    assert(virtio_net_process_tx(f.dev) == VIRTIO_NET_ERR_UNSUPPORTED);
    assert(f.sent == 0 && get_le(f.ram + TX_USED + 2, 2) == 0);
    assert(virtio_net_reset(f.dev));
    configure_queues(&f);
    assert(virtio_net_receive(f.dev, f.ram + TX_FRAME, 14) == VIRTIO_NET_ERR_INVALID);
    fixture_destroy(&f);
}

static void test_oversized_packets_are_not_transmitted_or_received(void) {
    struct fixture f;
    fixture_init(&f);
    negotiate_and_link(&f);
    configure_queues(&f);
    uint8_t frame[1515] = {0};
    make_tx(&f, 0, 0, TX_HDR, TX_FRAME, frame, sizeof frame);
    put_le(f.ram + TX_AVAIL + 2, 1, 2);
    assert(virtio_net_process_tx(f.dev) == VIRTIO_NET_ERR_UNSUPPORTED);
    assert(f.sent == 0 && get_le(f.ram + TX_USED + 2, 2) == 0);
    assert(virtio_net_receive(f.dev, frame, sizeof frame) == VIRTIO_NET_ERR_INVALID);
    assert(get_le(f.ram + RX_USED + 2, 2) == 0 && f.queue_irqs == 0);
    fixture_destroy(&f);
}

static void test_packet_size_boundary_is_1514_bytes(void) {
    struct fixture f;
    fixture_init(&f);
    negotiate_and_link(&f);
    configure_queues(&f);
    uint8_t frame[1515] = {0};

    make_tx(&f, 0, 0, TX_HDR, TX_FRAME, frame, 1514);
    put_le(f.ram + TX_AVAIL + 2, 1, 2);
    assert(virtio_net_process_tx(f.dev) == VIRTIO_NET_OK);
    assert(f.sent == 1 && f.sent_length == 1514);
    assert(get_le(f.ram + TX_USED + 2, 2) == 1);

    make_tx(&f, 1, 1, TX_HDR + 0x20, TX_FRAME + 0x800, frame, sizeof frame);
    put_le(f.ram + TX_AVAIL + 6, 1, 2);
    put_le(f.ram + TX_AVAIL + 2, 2, 2);
    assert(virtio_net_process_tx(f.dev) == VIRTIO_NET_ERR_UNSUPPORTED);
    assert(f.sent == 1 && get_le(f.ram + TX_USED + 2, 2) == 1);

    set_desc(&f, RX_DESC, 0, RX_FRAME, 1600, 2, 0);
    put_le(f.ram + RX_AVAIL + 4, 0, 2);
    put_le(f.ram + RX_AVAIL + 2, 1, 2);
    assert(virtio_net_receive(f.dev, frame, 1514) == VIRTIO_NET_OK);
    assert(get_le(f.ram + RX_USED + 2, 2) == 1);
    assert(get_le(f.ram + RX_USED + 8, 4) == NET_HDR_SIZE + 1514);
    fixture_destroy(&f);
}

int main(void) {
    test_features_config_and_link_state();
    test_config_status_field_is_absent_without_status_feature();
    test_tx_sends_payload_and_publishes_used_ring();
    test_tx_requires_backend_and_link_and_does_not_consume();
    test_rx_writes_header_frame_and_used_entry();
    test_rx_no_buffer_and_invalid_chain_do_not_publish();
    test_ring_wrap_irq_suppression_and_reset();
    test_invalid_queue_overlap_dma_failure_and_backend_failure();
    test_unsupported_tx_header_and_host_pointer_are_rejected();
    test_oversized_packets_are_not_transmitted_or_received();
    test_packet_size_boundary_is_1514_bytes();
    puts("VirtIO-net feature/config, TX/RX split rings, IRQ, wrap, link, reset and failure tests passed");
    return 0;
}
