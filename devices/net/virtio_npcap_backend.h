#ifndef CROS_VIRTIO_NPCAP_BACKEND_H
#define CROS_VIRTIO_NPCAP_BACKEND_H

#include "../e1000/e1000_host_packet.h"
#include "../virtio_net/virtio_net.h"
#include "../virtio_net/virtio_net_pci.h"
#include "ethernet_rx_filter.h"
#include "windows_nic_link.h"
#include "virtio_host_rx.h"

#define VIRTIO_NPCAP_BPF_FILTER_MAX 4096u

/* The adapter must compile and install this filter on the active capture
 * handle. A false return means the requested filter is not confirmed active;
 * the backend will explicitly reinstall its prior filter or disable RX. */
typedef bool (*virtio_npcap_filter_install_fn)(void *context,
                                               const char *expression);

enum virtio_npcap_poll_result {
    VIRTIO_NPCAP_POLL_EMPTY = 0,
    VIRTIO_NPCAP_POLL_QUEUED,
    VIRTIO_NPCAP_POLL_DELIVERED,
    VIRTIO_NPCAP_POLL_DROPPED_DESTINATION,
    VIRTIO_NPCAP_POLL_RETAINED_NO_BUFFER,
    VIRTIO_NPCAP_POLL_UNSUPPORTED_FCS,
    VIRTIO_NPCAP_POLL_PROVIDER_ERROR,
    VIRTIO_NPCAP_POLL_DEVICE_ERROR,
    VIRTIO_NPCAP_POLL_INVALID
};

/* Opt-in adapter between the existing Windows Npcap packet handle and the
 * VirtIO-net packet core. It never assumes Npcap's usual FCS stripping is
 * universal: caller must explicitly assert FCS absence for the selected
 * adapter before receive frames can enter the guest. */
struct virtio_npcap_backend {
    struct e1000_host_packet *packet;
    char adapter[E1000_NPCAP_ERRBUF_SIZE];
    uint8_t mac[6];
    bool fcs_absence_asserted;
    const struct windows_nic_link_api *link_api;
    struct virtio_net_pci *device;
    struct ethernet_rx_filter filter;
    struct virtio_host_rx rx;
    enum e1000_host_packet_result last_provider_result;
    virtio_npcap_filter_install_fn install_filter;
    void *install_filter_context;
    bool capture_filter_installed;
};

bool virtio_npcap_backend_init(struct virtio_npcap_backend *,
    struct e1000_host_packet *, const char *adapter, const uint8_t mac[6],
    bool fcs_absence_asserted, const struct windows_nic_link_api *link_api);
bool virtio_npcap_backend_device_ops(struct virtio_npcap_backend *,
    struct virtio_net_backend *);
bool virtio_npcap_backend_bind_pci(struct virtio_npcap_backend *,
    struct virtio_net_pci *);
/* Detach before destroying the bound PCI device. This discards any frame
 * retained for its RX queues but leaves the capture handle and BPF filter
 * active so a later PCI instance can be bound safely. */
bool virtio_npcap_backend_unbind_pci(struct virtio_npcap_backend *,
    struct virtio_net_pci *);
/* Call after guest TX notify. Accepted only if Npcap accepted the raw frame. */
bool virtio_npcap_backend_send(void *, const uint8_t *, size_t);
bool virtio_npcap_backend_link_up(void *);
bool virtio_npcap_backend_add_multicast(struct virtio_npcap_backend *,
    const uint8_t mac[6]);
/* Build an exact Ethernet destination BPF expression. The output buffer is
 * unchanged on failure. MAC bytes are rendered as hex; they are never copied
 * as caller-controlled filter syntax. */
bool virtio_npcap_filter_expression(const struct ethernet_rx_filter *,
    char *output, size_t output_size);
/* Install the generated filter before binding/polling. A backend refuses to
 * attach to the guest RX path until installation succeeds. */
bool virtio_npcap_backend_install_capture_filter(
    struct virtio_npcap_backend *, virtio_npcap_filter_install_fn,
    void *context);
/* Poll one host frame or retry the single retained frame. Serialized with the
 * VMM's guest-execution loop; it does not create a capture thread. */
enum virtio_npcap_poll_result virtio_npcap_backend_poll_rx(
    struct virtio_npcap_backend *, struct virtio_net_pci *);

#endif
