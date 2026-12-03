#ifndef CROS_ETHERNET_RX_FILTER_H
#define CROS_ETHERNET_RX_FILTER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ETHERNET_RX_MAX_MULTICAST 64u
#define ETHERNET_RX_MAX_FRAME 1514u

enum ethernet_fcs_provenance {
    ETHERNET_FCS_UNKNOWN = 0,
    ETHERNET_FCS_ABSENT,
    ETHERNET_FCS_PRESENT
};

enum ethernet_rx_decision {
    ETHERNET_RX_ACCEPT_UNICAST = 0,
    ETHERNET_RX_ACCEPT_BROADCAST,
    ETHERNET_RX_ACCEPT_MULTICAST,
    ETHERNET_RX_ACCEPT_PROMISCUOUS,
    ETHERNET_RX_DROP_DESTINATION,
    ETHERNET_RX_REJECT_FRAME,
    ETHERNET_RX_REJECT_FCS
};

struct ethernet_rx_filter {
    uint8_t mac[6];
    uint8_t multicast[ETHERNET_RX_MAX_MULTICAST][6];
    size_t multicast_count;
    bool all_multicast;
    bool promiscuous;
};

bool ethernet_rx_filter_init(struct ethernet_rx_filter *, const uint8_t mac[6]);
bool ethernet_rx_filter_add_multicast(struct ethernet_rx_filter *,
                                      const uint8_t mac[6]);
enum ethernet_rx_decision ethernet_rx_filter_frame(
    const struct ethernet_rx_filter *, const uint8_t *frame, size_t length,
    enum ethernet_fcs_provenance fcs);

#endif
