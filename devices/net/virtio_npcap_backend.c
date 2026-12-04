#include "virtio_npcap_backend.h"

#include <stdio.h>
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
        !backend->packet->open || backend->device ||
        !backend->capture_filter_installed) return false;
    if (!virtio_host_rx_init(&backend->rx, &backend->filter,
                             deliver_frame, backend)) return false;
    backend->device = device;
    return true;
}

bool virtio_npcap_backend_unbind_pci(struct virtio_npcap_backend *backend,
        struct virtio_net_pci *device) {
    if (!backend || !device || backend->device != device) return false;
    /* A retained packet was captured for delivery into this device's RX
     * queues. Do not carry it across destruction and accidentally submit it
     * to a later device instance through a recycled pointer. The capture
     * handle/filter remain owned by the backend. */
    backend->device = NULL;
    memset(&backend->rx, 0, sizeof backend->rx);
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
    if (!backend) return false;
    size_t previous_count = backend->filter.multicast_count;
    if (!ethernet_rx_filter_add_multicast(&backend->filter, mac))
        return false;
    if (backend->capture_filter_installed &&
        !virtio_npcap_backend_install_capture_filter(backend,
            backend->install_filter, backend->install_filter_context)) {
        /* Do not report a group as joined if the host-side capture filter
         * could not be expanded to pass that destination. */
        if (backend->filter.multicast_count > previous_count) {
            --backend->filter.multicast_count;
            memset(backend->filter.multicast[backend->filter.multicast_count],
                   0, 6);
        }
        /* A failed pcap_setfilter call does not give this layer enough
         * information to assume the previous capture program is still live.
         * Reinstall the old expression explicitly; if that also fails, RX
         * remains disabled until a later successful install. */
        (void)virtio_npcap_backend_install_capture_filter(backend,
            backend->install_filter, backend->install_filter_context);
        return false;
    }
    return true;
}

static bool valid_group_mac(const uint8_t mac[6]) {
    static const uint8_t broadcast[6] = {255,255,255,255,255,255};
    return mac && (mac[0] & 1u) && memcmp(mac, broadcast, 6) != 0;
}

static bool append_mac(char *buffer, size_t capacity, size_t *length,
                       const uint8_t mac[6]) {
    int written = snprintf(buffer + *length, capacity - *length,
        "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2],
        mac[3], mac[4], mac[5]);
    if (written < 0 || (size_t)written >= capacity - *length) return false;
    *length += (size_t)written;
    return true;
}

static bool append_literal(char *buffer, size_t capacity, size_t *length,
                           const char *literal) {
    size_t count = strlen(literal);
    if (*length >= capacity || count >= capacity - *length) return false;
    memcpy(buffer + *length, literal, count);
    *length += count;
    buffer[*length] = 0;
    return true;
}

bool virtio_npcap_filter_expression(const struct ethernet_rx_filter *filter,
        char *output, size_t output_size) {
    if (!filter || !output || !output_size ||
        filter->multicast_count > ETHERNET_RX_MAX_MULTICAST ||
        (filter->mac[0] & 1u) || filter->promiscuous ||
        filter->all_multicast) return false;

    static const uint8_t broadcast[6] = {255,255,255,255,255,255};
    static const uint8_t zero[6] = {0};
    if (memcmp(filter->mac, broadcast, 6) == 0 ||
        memcmp(filter->mac, zero, 6) == 0) return false;
    for (size_t i = 0; i < filter->multicast_count; ++i) {
        if (!valid_group_mac(filter->multicast[i])) return false;
        for (size_t j = 0; j < i; ++j)
            if (memcmp(filter->multicast[i], filter->multicast[j], 6) == 0)
                return false;
    }

    /* Format in a fixed-size temporary so failure never partially overwrites
     * the caller's output. Exact destination predicates keep the generated
     * syntax independent of user strings and adapter names. */
    char expression[VIRTIO_NPCAP_BPF_FILTER_MAX];
    size_t length = 0;
    expression[0] = 0;
    if (!append_literal(expression, sizeof expression, &length, "ether dst ") ||
        !append_mac(expression, sizeof expression, &length, filter->mac) ||
        !append_literal(expression, sizeof expression, &length,
                        " or ether dst ff:ff:ff:ff:ff:ff")) return false;
    for (size_t i = 0; i < filter->multicast_count; ++i) {
        if (!append_literal(expression, sizeof expression, &length,
                            " or ether dst ") ||
            !append_mac(expression, sizeof expression, &length,
                         filter->multicast[i])) return false;
    }
    if (length + 1 > output_size) return false;
    memcpy(output, expression, length + 1);
    return true;
}

bool virtio_npcap_backend_install_capture_filter(
        struct virtio_npcap_backend *backend,
        virtio_npcap_filter_install_fn install, void *context) {
    if (!backend || !backend->packet || !backend->packet->open || !install)
        return false;
    char expression[VIRTIO_NPCAP_BPF_FILTER_MAX];
    if (!virtio_npcap_filter_expression(&backend->filter, expression,
                                        sizeof expression) ||
        !install(context, expression)) {
        backend->capture_filter_installed = false;
        return false;
    }
    backend->install_filter = install;
    backend->install_filter_context = context;
    backend->capture_filter_installed = true;
    return true;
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
        !backend->capture_filter_installed || !backend->device ||
        backend->device != device)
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
