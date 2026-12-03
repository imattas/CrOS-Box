#include "e1000_host_link.h"

#include <string.h>

void e1000_host_link_init(struct e1000_host_link *link,
                          struct e1000_host_packet *packet) {
    if (!link) return;
    memset(link, 0, sizeof *link);
    link->packet = packet;
    link->tx_result = E1000_HOST_PACKET_OK;
    link->rx_provider_result = E1000_HOST_PACKET_OK;
}

bool e1000_host_link_tx_sink(void *context, const uint8_t *frame,
                             size_t length) {
    struct e1000_host_link *link = context;
    if (!link || !link->packet) return false;
    link->tx_result = e1000_host_packet_send(link->packet, frame, length);
    return link->tx_result == E1000_HOST_PACKET_OK;
}

enum e1000_host_link_rx_result e1000_host_link_poll_rx(
    struct e1000_host_link *link) {
    if (!link || !link->packet) return E1000_HOST_LINK_RX_PROVIDER_ERROR;
    link->rx_provider_result = e1000_host_packet_receive(
        link->packet, link->rx_bytes, sizeof link->rx_bytes, &link->rx_frame);
    if (link->rx_provider_result == E1000_HOST_PACKET_WOULD_BLOCK)
        return E1000_HOST_LINK_RX_IDLE;
    if (link->rx_provider_result != E1000_HOST_PACKET_OK)
        return E1000_HOST_LINK_RX_PROVIDER_ERROR;

    /* Deliberately do not call e1000_bus_receive_packet()/e1000_rx_complete().
     * Those APIs take a packet already accepted by the MAC plus real checksum
     * metadata; the Npcap provider cannot establish either contract, and its
     * pcap header has no FCS provenance. Stopping here prevents fake RX DMA,
     * descriptor completion, or an interrupt that could look like success. */
    return E1000_HOST_LINK_RX_UNSUPPORTED_MAC_CONTRACT;
}
