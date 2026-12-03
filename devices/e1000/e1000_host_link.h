#ifndef CROS_E1000_HOST_LINK_H
#define CROS_E1000_HOST_LINK_H

#include "e1000_host_packet.h"

/* Runtime boundary between the e1000 descriptor engine and a host Ethernet
 * provider. TX is a direct provider handoff. RX is intentionally only a
 * poll-and-stop boundary until the device model has a documented MAC receive
 * pipeline that can derive filtering, FCS, and checksum results. */
enum e1000_host_link_rx_result {
    E1000_HOST_LINK_RX_IDLE = 0,
    E1000_HOST_LINK_RX_UNSUPPORTED_MAC_CONTRACT,
    E1000_HOST_LINK_RX_PROVIDER_ERROR
};

struct e1000_host_link {
    struct e1000_host_packet *packet;
    enum e1000_host_packet_result tx_result;
    enum e1000_host_packet_result rx_provider_result;
    struct e1000_host_frame rx_frame;
    uint8_t rx_bytes[E1000_HOST_PACKET_MAX];
};

void e1000_host_link_init(struct e1000_host_link *,
                          struct e1000_host_packet *);
bool e1000_host_link_tx_sink(void *, const uint8_t *, size_t);
enum e1000_host_link_rx_result e1000_host_link_poll_rx(
    struct e1000_host_link *);

#endif
