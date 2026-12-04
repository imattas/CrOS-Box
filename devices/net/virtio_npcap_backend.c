#include "virtio_npcap_backend.h"

#include <string.h>

static bool valid_adapter(const char *adapter) {
    return adapter && adapter[0] &&
        strlen(adapter) < E1000_NPCAP_ERRBUF_SIZE;
}

static enum virtio_net_result deliver_frame(void *context,
        const uint8_t *frame, size_t length) {
    struct virtio_npcap_backend *backend = context;
    if (!backend || !backend->device) return VIRTIO_NET_ERR_INVALID;
    return virtio_net_pci_receive(backend->device, frame, length);
}

bool virtio_npcap_backend_init(struct virtio_npcap_backend *backend,
        struct e1000_host_packet *packet, const char *adapter,
        const uint8_t mac[6], bool fcs_absence_asserted,
        const struct windows_nic_link_api *link_api) {
    if (!backend || !packet || !packet->open || !valid_adapter(adapter) ||
        !mac || (link_api && (!link_api->resolve || !link_api->read_row)))
        return false;
    struct virtio_npcap_backend initialized = {0};
    if (!ethernet_rx_filter_init(&initialized.filter, mac)) return false;
    size_t length = strlen(adapter);
    memcpy(initialized.adapter, adapter, length + 1);
    memcpy(initialized.mac, mac, sizeof initialized.mac);
    initialized.packet = packet;
    initialized.fcs_absence_asserted = fcs_absence_asserted;
    initialized.link_api = link_api;
    *backend = initialized;
    return true;
}

bool virtio_npcap_backend_device_ops(struct virtio_npcap_backend *backend,
        struct virtio_net_backend *net_backend) {
    if (!backend || !net_backend || !backend->packet ||
        !backend->packet->open || backend->device) return false;
    *net_backend = (struct virtio_net_backend){
        .context = backend,
        .link_up = virtio_npcap_backend_link_up,
        .send = virtio_npcap_backend_send
    };
    return true;
}

bool virtio_npcap_backend_bind_pci(struct virtio_npcap_backend *backend,
        struct virtio_net_pci *device) {
    if (!backend || !device || !backend->packet ||
        !backend->packet->open || backend->device) return false;
    if (!virtio_host_rx_init(&backend->rx, &backend->filter,
                             deliver_frame, backend)) return false;
    backend->device = device;
    return true;
}

bool virtio_npcap_backend_link_up(void *context) {
    struct virtio_npcap_backend *backend = context;
    if (!backend || !backend->packet || !backend->packet->open)
        return false;
    return windows_nic_link_query(backend->adapter, backend->link_api) ==
        WINDOWS_NIC_LINK_UP;
}

bool virtio_npcap_backend_send(void *context, const uint8_t *frame,
        size_t length) {
    struct virtio_npcap_backend *backend = context;
    if (!backend || !backend->packet || !backend->packet->open || !frame ||
        length < 14 || length > ETHERNET_RX_MAX_FRAME ||
        memcmp(frame + 6, backend->mac, sizeof backend->mac) != 0 ||
        !virtio_npcap_backend_link_up(backend))
        return false;
    return e1000_host_packet_send(backend->packet, frame, length) ==
        E1000_HOST_PACKET_OK;
}

bool virtio_npcap_backend_add_multicast(
        struct virtio_npcap_backend *backend, const uint8_t mac[6]) {
    return backend && ethernet_rx_filter_add_multicast(&backend->filter, mac);
}

static enum virtio_npcap_poll_result deliver_pending(
        struct virtio_npcap_backend *backend) {
    enum virtio_host_rx_deliver_result result =
        virtio_host_rx_deliver_pending(&backend->rx);
    switch (result) {
        case VIRTIO_HOST_RX_EMPTY: return VIRTIO_NPCAP_POLL_EMPTY;
        case VIRTIO_HOST_RX_DELIVERED: return VIRTIO_NPCAP_POLL_DELIVERED;
        case VIRTIO_HOST_RX_RETAINED_NO_BUFFER:
            return VIRTIO_NPCAP_POLL_RETAINED_NO_BUFFER;
        case VIRTIO_HOST_RX_RETAINED_ERROR:
        default: return VIRTIO_NPCAP_POLL_DEVICE_ERROR;
    }
}

enum virtio_npcap_poll_result virtio_npcap_backend_poll_rx(
        struct virtio_npcap_backend *backend,
        struct virtio_net_pci *device) {
    if (!backend || !backend->packet || !backend->packet->open ||
        !backend->device || backend->device != device)
        return VIRTIO_NPCAP_POLL_INVALID;
    if (virtio_host_rx_has_pending(&backend->rx))
        return deliver_pending(backend);

    uint8_t bytes[E1000_HOST_PACKET_MAX];
    struct e1000_host_frame host_frame = {0};
    backend->last_provider_result = e1000_host_packet_receive(
        backend->packet, bytes, sizeof bytes, &host_frame);
    if (backend->last_provider_result == E1000_HOST_PACKET_WOULD_BLOCK)
        return VIRTIO_NPCAP_POLL_EMPTY;
    if (backend->last_provider_result != E1000_HOST_PACKET_OK)
        return VIRTIO_NPCAP_POLL_PROVIDER_ERROR;

    if (host_frame.fcs_state == E1000_HOST_FCS_UNKNOWN) {
        if (!backend->fcs_absence_asserted)
            return VIRTIO_NPCAP_POLL_UNSUPPORTED_FCS;
        host_frame.fcs_state = E1000_HOST_FCS_ABSENT;
    }
    enum virtio_host_rx_submit_result queued = virtio_host_rx_submit(
        &backend->rx, &host_frame, bytes, host_frame.length);
    if (queued == VIRTIO_HOST_RX_DROPPED_DESTINATION)
        return VIRTIO_NPCAP_POLL_DROPPED_DESTINATION;
    if (queued == VIRTIO_HOST_RX_REJECTED_FCS)
        return VIRTIO_NPCAP_POLL_UNSUPPORTED_FCS;
    if (queued != VIRTIO_HOST_RX_QUEUED)
        return VIRTIO_NPCAP_POLL_DEVICE_ERROR;
    return VIRTIO_NPCAP_POLL_QUEUED;
}
