#include "ethernet_rx_filter.h"

#include <string.h>

static bool is_broadcast(const uint8_t mac[6]) {
    static const uint8_t broadcast[6] = {255,255,255,255,255,255};
    return memcmp(mac, broadcast, sizeof broadcast) == 0;
}

static bool is_zero(const uint8_t mac[6]) {
    static const uint8_t zero[6] = {0};
    return memcmp(mac, zero, sizeof zero) == 0;
}

bool ethernet_rx_filter_init(struct ethernet_rx_filter *filter,
                             const uint8_t mac[6]) {
    if (!filter || !mac || (mac[0] & 1u) || is_zero(mac) ||
        is_broadcast(mac))
        return false;
    *filter = (struct ethernet_rx_filter){0};
    memcpy(filter->mac, mac, sizeof filter->mac);
    return true;
}

bool ethernet_rx_filter_add_multicast(struct ethernet_rx_filter *filter,
                                      const uint8_t mac[6]) {
    if (!filter || !mac || !(mac[0] & 1u) || is_broadcast(mac)) return false;
    for (size_t i = 0; i < filter->multicast_count; ++i)
        if (memcmp(filter->multicast[i], mac, 6) == 0) return true;
    if (filter->multicast_count >= ETHERNET_RX_MAX_MULTICAST) return false;
    memcpy(filter->multicast[filter->multicast_count++], mac, 6);
    return true;
}

enum ethernet_rx_decision ethernet_rx_filter_frame(
    const struct ethernet_rx_filter *filter, const uint8_t *frame,
    size_t length, enum ethernet_fcs_provenance fcs) {
    if (!filter || !frame || filter->multicast_count > ETHERNET_RX_MAX_MULTICAST ||
        length < 14 || length > ETHERNET_RX_MAX_FRAME)
        return ETHERNET_RX_REJECT_FRAME;
    /* Ethernet FCS is outside this helper's accepted packet contract. In
     * particular, UNKNOWN must not be treated as ABSENT. */
    if (fcs != ETHERNET_FCS_ABSENT) return ETHERNET_RX_REJECT_FCS;

    const uint8_t *destination = frame;
    if (filter->promiscuous) return ETHERNET_RX_ACCEPT_PROMISCUOUS;
    if (is_broadcast(destination)) return ETHERNET_RX_ACCEPT_BROADCAST;
    if (!(destination[0] & 1u))
        return memcmp(destination, filter->mac, 6) == 0 ?
            ETHERNET_RX_ACCEPT_UNICAST : ETHERNET_RX_DROP_DESTINATION;
    if (filter->all_multicast) return ETHERNET_RX_ACCEPT_MULTICAST;
    for (size_t i = 0; i < filter->multicast_count; ++i)
        if (memcmp(filter->multicast[i], destination, 6) == 0)
            return ETHERNET_RX_ACCEPT_MULTICAST;
    return ETHERNET_RX_DROP_DESTINATION;
}
