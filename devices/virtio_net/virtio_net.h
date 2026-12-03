#ifndef CROS_VIRTIO_NET_H
#define CROS_VIRTIO_NET_H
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
    VIRTIO_NET_OK=0, VIRTIO_NET_EMPTY=1, VIRTIO_NET_NO_BACKEND=2,
    VIRTIO_NET_LINK_DOWN=3, VIRTIO_NET_NO_RX_BUFFER=4,
    VIRTIO_NET_ERR_INVALID=-1, VIRTIO_NET_ERR_STATE=-2,
    VIRTIO_NET_ERR_DMA=-3, VIRTIO_NET_ERR_UNSUPPORTED=-4,
    VIRTIO_NET_ERR_BACKEND=-5
};
struct virtio_net;
struct virtio_net_backend {
    void *context;
    bool (*link_up)(void *context);
    bool (*send)(void *context,const uint8_t *frame,size_t length);
};
typedef void (*virtio_net_config_irq)(void *context);
/* Packet core only. Queue and DMA ownership belongs to the transport. */
struct virtio_net *virtio_net_create(const uint8_t mac[6],
    virtio_net_config_irq,void *irq_context);
void virtio_net_destroy(struct virtio_net *);
bool virtio_net_reset(struct virtio_net *);
uint64_t virtio_net_device_features(const struct virtio_net *);
bool virtio_net_negotiate_features(struct virtio_net *,uint64_t);
bool virtio_net_features_negotiated(const struct virtio_net *);
uint64_t virtio_net_negotiated_features(const struct virtio_net *);
bool virtio_net_attach_backend(struct virtio_net *,const struct virtio_net_backend *);
bool virtio_net_detach_backend(struct virtio_net *);
enum virtio_net_result virtio_net_refresh_link(struct virtio_net *);
bool virtio_net_link_is_up(const struct virtio_net *);
bool virtio_net_config_read(const struct virtio_net *,unsigned,unsigned,uint64_t *);
/* packet includes the modern 12-byte TX header; backend sees only Ethernet. */
enum virtio_net_result virtio_net_transmit(struct virtio_net *,const uint8_t *,size_t);
/* Builds the modern 12-byte RX header plus frame into caller storage. */
enum virtio_net_result virtio_net_build_receive(struct virtio_net *,
    const uint8_t *,size_t,uint8_t *,size_t,size_t *);
#endif
