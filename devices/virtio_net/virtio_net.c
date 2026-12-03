#include "virtio_net.h"

#include <stdlib.h>
#include <string.h>

#define VNET_FEATURES (VIRTIO_NET_F_VERSION_1 | VIRTIO_NET_F_MAC | VIRTIO_NET_F_STATUS)
#define VNET_MAX_QUEUE 256u
#define VNET_MAX_MESSAGE 65536u
#define VNET_MAX_PACKET 1514u
#define VNET_TX_HDR_SIZE VIRTIO_NET_HDR_SIZE
#define VNET_RX_HDR_SIZE VIRTIO_NET_HDR_SIZE

struct queue_state {
    struct virtio_split *ring;
    uint64_t desc, avail, used;
    unsigned size;
};

struct virtio_net {
    struct guest_memory mem;
    virtio_dma_allow allow;
    void *dma_context;
    virtio_net_irq irq;
    void *irq_context;
    struct queue_state queues[2];
    struct virtio_net_backend backend;
    uint64_t negotiated_features;
    uint8_t mac[6];
    uint8_t config_generation;
    bool features_negotiated;
    bool backend_attached;
    bool link_up;
};

static bool overlap(uint64_t a, uint64_t n, uint64_t b, uint64_t m) {
    return n && m && (a <= b ? b - a < n : a - b < m);
}

static size_t region_size(const struct queue_state *q, unsigned region) {
    if (region == 0) return 16u * q->size;
    if (region == 1) return 4u + 2u * q->size;
    return 4u + 8u * q->size;
}

static bool host_ok(const struct virtio_net *d, const void *pointer, size_t length) {
    uintptr_t address = (uintptr_t)pointer;
    return (!length || (pointer && length <= UINTPTR_MAX - address)) &&
        !overlap(address, length, (uintptr_t)d, sizeof(*d)) &&
        !overlap(address, length, (uintptr_t)d->mem.data, d->mem.size);
}

static bool valid_mac(const uint8_t mac[6]) {
    static const uint8_t zero[6] = {0};
    static const uint8_t broadcast[6] = {0xff,0xff,0xff,0xff,0xff,0xff};
    return mac && !(mac[0] & 1u) && memcmp(mac, zero, sizeof zero) &&
        memcmp(mac, broadcast, sizeof broadcast);
}

static uint64_t load_le(const uint8_t *p, unsigned width) {
    uint64_t value = 0;
    for (unsigned i = 0; i < width; ++i) value |= (uint64_t)p[i] << (8u * i);
    return value;
}

static void store_le(uint8_t *p, uint64_t value, unsigned width) {
    for (unsigned i = 0; i < width; ++i) p[i] = (uint8_t)(value >> (8u * i));
}

static bool queue_disjoint(const struct virtio_net *d, unsigned index,
                           unsigned size, uint64_t desc,
                           uint64_t avail, uint64_t used) {
    const struct queue_state *other = &d->queues[index ^ 1u];
    if (!other->ring) return true;
    uint64_t starts[3] = {desc, avail, used};
    size_t sizes[3] = {16u * size, 4u + 2u * size, 4u + 8u * size};
    for (unsigned a = 0; a < 3; ++a)
        for (unsigned b = 0; b < 3; ++b)
            if (overlap(starts[a], sizes[a],
                        b == 0 ? other->desc : b == 1 ? other->avail : other->used,
                        region_size(other, b))) return false;
    return true;
}

struct virtio_net *virtio_net_create(struct guest_memory mem,
        virtio_dma_allow allow, void *dma_context, virtio_net_irq irq,
        void *irq_context, const uint8_t mac[6]) {
    if (!mem.data || !mem.size || mem.size > UINTPTR_MAX - (uintptr_t)mem.data ||
        !allow || !irq || !valid_mac(mac)) return NULL;
    struct virtio_net *d = calloc(1, sizeof(*d));
    if (!d) return NULL;
    d->mem = mem;
    d->allow = allow;
    d->dma_context = dma_context;
    d->irq = irq;
    d->irq_context = irq_context;
    memcpy(d->mac, mac, sizeof d->mac);
    return d;
}

void virtio_net_destroy(struct virtio_net *d) {
    if (!d) return;
    for (unsigned i = 0; i < 2; ++i) virtio_split_destroy(d->queues[i].ring);
    free(d);
}

bool virtio_net_reset(struct virtio_net *d) {
    if (!d) return false;
    for (unsigned i = 0; i < 2; ++i) {
        virtio_split_destroy(d->queues[i].ring);
        memset(&d->queues[i], 0, sizeof d->queues[i]);
    }
    d->features_negotiated = false;
    d->negotiated_features = 0;
    d->config_generation = 0;
    return true;
}

uint64_t virtio_net_device_features(const struct virtio_net *d) {
    return d ? VNET_FEATURES : 0;
}

bool virtio_net_negotiate_features(struct virtio_net *d, uint64_t features) {
    if (!d || d->features_negotiated || !(features & VIRTIO_NET_F_VERSION_1) ||
        (features & ~VNET_FEATURES)) return false;
    d->negotiated_features = features;
    d->features_negotiated = true;
    return true;
}

bool virtio_net_features_negotiated(const struct virtio_net *d) {
    return d && d->features_negotiated;
}

uint64_t virtio_net_negotiated_features(const struct virtio_net *d) {
    return d && d->features_negotiated ? d->negotiated_features : 0;
}

bool virtio_net_attach_backend(struct virtio_net *d,
        const struct virtio_net_backend *backend) {
    if (!d || !backend || !backend->link_up || !backend->send ||
        d->backend_attached) return false;
    d->backend = *backend;
    d->backend_attached = true;
    return true;
}

bool virtio_net_detach_backend(struct virtio_net *d) {
    if (!d || !d->backend_attached) return false;
    d->backend = (struct virtio_net_backend){0};
    d->backend_attached = false;
    if (d->link_up) {
        d->link_up = false;
        d->config_generation++;
        d->irq(d->irq_context, VIRTIO_NET_QUEUE_RX, true);
    }
    return true;
}

enum virtio_net_result virtio_net_refresh_link(struct virtio_net *d) {
    if (!d) return VIRTIO_NET_ERR_INVALID;
    bool now = d->backend_attached && d->backend.link_up(d->backend.context);
    if (now != d->link_up) {
        d->link_up = now;
        d->config_generation++;
        d->irq(d->irq_context, VIRTIO_NET_QUEUE_RX, true);
    }
    return VIRTIO_NET_OK;
}

bool virtio_net_link_is_up(const struct virtio_net *d) {
    return d && d->backend_attached && d->link_up;
}

uint8_t virtio_net_config_generation(const struct virtio_net *d) {
    return d ? d->config_generation : 0;
}

bool virtio_net_config_read(const struct virtio_net *d, unsigned offset,
        unsigned width, uint64_t *value) {
    if (!d || !host_ok(d, value, sizeof(*value)) ||
        (width != 1 && width != 2 && width != 4) || (offset & (width - 1u)) ||
        offset > 8u - width) return false;
    if (offset >= 6u && (!d->features_negotiated ||
        !(d->negotiated_features & VIRTIO_NET_F_STATUS))) return false;
    uint8_t bytes[8] = {0};
    memcpy(bytes, d->mac, sizeof d->mac);
    uint16_t status = virtio_net_link_is_up(d) ? VIRTIO_NET_S_LINK_UP : 0;
    store_le(bytes + 6, status, 2);
    *value = load_le(bytes + offset, width);
    return true;
}

bool virtio_net_configure_queue(struct virtio_net *d, unsigned queue,
        unsigned size, uint64_t desc, uint64_t avail, uint64_t used) {
    if (!d || queue >= 2 || d->queues[queue].ring || !size ||
        size > VNET_MAX_QUEUE || (size & (size - 1u)) || (desc & 15u) ||
        (avail & 1u) || (used & 3u) ||
        !queue_disjoint(d, queue, size, desc, avail, used)) return false;
    struct virtio_split *ring = virtio_split_create(d->mem, size, desc, avail,
                                                     used, d->allow, d->dma_context);
    if (!ring) return false;
    d->queues[queue] = (struct queue_state){ring, desc, avail, used, size};
    return true;
}

bool virtio_net_queue_configured(const struct virtio_net *d, unsigned queue) {
    return d && queue < 2 && d->queues[queue].ring != NULL;
}

static bool tx_header_supported(const uint8_t *header) {
    for (unsigned i = 0; i < VNET_TX_HDR_SIZE; ++i)
        if (header[i]) return false;
    return true;
}

enum virtio_net_result virtio_net_process_tx(struct virtio_net *d) {
    if (!d) return VIRTIO_NET_ERR_INVALID;
    if (!d->features_negotiated || !d->queues[VIRTIO_NET_QUEUE_TX].ring)
        return VIRTIO_NET_ERR_STATE;
    if (!d->backend_attached) return VIRTIO_NET_NO_BACKEND;
    if (!virtio_net_link_is_up(d)) return VIRTIO_NET_LINK_DOWN;
    uint8_t packet[VNET_MAX_MESSAGE];
    size_t readable = 0, writable = 0;
    int taken = virtio_split_take(d->queues[VIRTIO_NET_QUEUE_TX].ring,
        packet, sizeof packet, &readable, &writable);
    if (!taken) return VIRTIO_NET_EMPTY;
    if (taken < 0) return VIRTIO_NET_ERR_DMA;
    if (writable || readable < VNET_TX_HDR_SIZE + 14u ||
        !tx_header_supported(packet)) return VIRTIO_NET_ERR_UNSUPPORTED;
    if (readable - VNET_TX_HDR_SIZE > VNET_MAX_PACKET)
        return VIRTIO_NET_ERR_UNSUPPORTED;
    if (!d->backend.send(d->backend.context, packet + VNET_TX_HDR_SIZE,
                         readable - VNET_TX_HDR_SIZE)) return VIRTIO_NET_ERR_BACKEND;
    bool notify = false;
    if (!virtio_split_finish(d->queues[VIRTIO_NET_QUEUE_TX].ring, NULL, 0,
                             &notify)) return VIRTIO_NET_ERR_DMA;
    if (notify) d->irq(d->irq_context, VIRTIO_NET_QUEUE_TX, false);
    return VIRTIO_NET_OK;
}

enum virtio_net_result virtio_net_receive(struct virtio_net *d,
        const uint8_t *frame, size_t length) {
    if (!d || !frame) return VIRTIO_NET_ERR_INVALID;
    if (!host_ok(d, frame, length)) return VIRTIO_NET_ERR_INVALID;
    if (length < 14u || length > VNET_MAX_PACKET)
        return VIRTIO_NET_ERR_INVALID;
    if (!d->features_negotiated || !d->queues[VIRTIO_NET_QUEUE_RX].ring)
        return VIRTIO_NET_ERR_STATE;
    if (!d->backend_attached) return VIRTIO_NET_NO_BACKEND;
    if (!virtio_net_link_is_up(d)) return VIRTIO_NET_LINK_DOWN;
    uint8_t packet[VNET_MAX_MESSAGE] = {0};
    size_t readable = 0, writable = 0;
    int taken = virtio_split_take(d->queues[VIRTIO_NET_QUEUE_RX].ring,
        NULL, 0, &readable, &writable);
    if (!taken) return VIRTIO_NET_NO_RX_BUFFER;
    if (taken < 0 || readable || writable < VNET_RX_HDR_SIZE + length)
        return VIRTIO_NET_ERR_DMA;
    store_le(packet + 10, 1, 2); /* No MRG_RXBUF: modern header num_buffers is one. */
    memcpy(packet + VNET_RX_HDR_SIZE, frame, length);
    bool notify = false;
    if (!virtio_split_finish(d->queues[VIRTIO_NET_QUEUE_RX].ring, packet,
                             VNET_RX_HDR_SIZE + length, &notify))
        return VIRTIO_NET_ERR_DMA;
    if (notify) d->irq(d->irq_context, VIRTIO_NET_QUEUE_RX, false);
    return VIRTIO_NET_OK;
}
