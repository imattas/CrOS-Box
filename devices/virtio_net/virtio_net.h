#ifndef CROS_VIRTIO_NET_H
#define CROS_VIRTIO_NET_H

#include "virtio_split.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define VIRTIO_NET_F_MAC       (UINT64_C(1) << 5)
#define VIRTIO_NET_F_STATUS    (UINT64_C(1) << 16)
#define VIRTIO_NET_F_VERSION_1 (UINT64_C(1) << 32)
#define VIRTIO_NET_S_LINK_UP   UINT16_C(1)
#define VIRTIO_NET_HDR_SIZE    12u
#define VIRTIO_NET_QUEUE_RX    0u
#define VIRTIO_NET_QUEUE_TX    1u

enum virtio_net_result {
    VIRTIO_NET_OK = 0,
    VIRTIO_NET_EMPTY = 1,
    VIRTIO_NET_NO_BACKEND = 2,
    VIRTIO_NET_LINK_DOWN = 3,
    VIRTIO_NET_NO_RX_BUFFER = 4,
    VIRTIO_NET_ERR_INVALID = -1,
    VIRTIO_NET_ERR_STATE = -2,
    VIRTIO_NET_ERR_DMA = -3,
    VIRTIO_NET_ERR_UNSUPPORTED = -4,
    VIRTIO_NET_ERR_BACKEND = -5
};

struct virtio_net;
struct virtio_net_backend {
    void *context;
    /* Must report actual backend carrier state, not configured intent. */
    bool (*link_up)(void *context);
    /* Synchronous acceptance only. False leaves TX work pending/uncompleted. */
    bool (*send)(void *context, const uint8_t *frame, size_t length);
};
typedef void (*virtio_net_irq)(void *context, unsigned queue, bool config_change);

/* All APIs are serialized against guest execution and each other. DMA policy
 * must remain pure/stable for the duration of each call. Backends and IRQ
 * callbacks must not reenter this device. The model offers one modern split
 * RX/TX pair and VERSION_1|MAC|STATUS; all optional offloads are unsupported. */
struct virtio_net *virtio_net_create(struct guest_memory, virtio_dma_allow,
    void *dma_context, virtio_net_irq, void *irq_context, const uint8_t mac[6]);
void virtio_net_destroy(struct virtio_net *);
bool virtio_net_reset(struct virtio_net *);
uint64_t virtio_net_device_features(const struct virtio_net *);
bool virtio_net_negotiate_features(struct virtio_net *, uint64_t features);
bool virtio_net_features_negotiated(const struct virtio_net *);
uint64_t virtio_net_negotiated_features(const struct virtio_net *);
bool virtio_net_attach_backend(struct virtio_net *, const struct virtio_net_backend *);
bool virtio_net_detach_backend(struct virtio_net *);
enum virtio_net_result virtio_net_refresh_link(struct virtio_net *);
bool virtio_net_link_is_up(const struct virtio_net *);
uint8_t virtio_net_config_generation(const struct virtio_net *);
bool virtio_net_config_read(const struct virtio_net *, unsigned offset,
    unsigned width, uint64_t *value);
bool virtio_net_configure_queue(struct virtio_net *, unsigned queue,
    unsigned size, uint64_t desc, uint64_t avail, uint64_t used);
bool virtio_net_queue_configured(const struct virtio_net *, unsigned queue);
/* Empty returns EMPTY. No backend/link-down returns without consuming a TX
 * chain. Unsupported headers, backend failures or DMA failures do not publish
 * a used entry; the owner must stop or reset rather than retry the pending
 * chain as if it completed. */
enum virtio_net_result virtio_net_process_tx(struct virtio_net *);
/* Inject one host-owned Ethernet packet (without VirtIO header) into RX queue
 * 0. A successful call writes the modern 12-byte header (num_buffers=1) and
 * packet to guest buffers before publishing the used entry. Input must not
 * alias device state or RAM. */
enum virtio_net_result virtio_net_receive(struct virtio_net *,
    const uint8_t *frame, size_t length);

#endif
