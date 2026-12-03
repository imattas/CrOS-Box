#include "../devices/net/ethernet_rx_filter.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void set_dst(uint8_t frame[1514], const uint8_t mac[6]) {
    memcpy(frame, mac, 6);
    memset(frame + 6, 0x22, 6);
    frame[12] = 0x08;
    frame[13] = 0x00;
}

int main(void) {
    static const uint8_t own[6] = {2,0,0,0,0,1};
    static const uint8_t other[6] = {2,0,0,0,0,2};
    static const uint8_t broadcast[6] = {255,255,255,255,255,255};
    static const uint8_t joined[6] = {1,0,0x5e,0,0,1};
    static const uint8_t unjoined[6] = {1,0,0x5e,0,0,2};
    struct ethernet_rx_filter filter;
    uint8_t frame[1514];

    assert(ethernet_rx_filter_init(&filter, own));
    assert(!ethernet_rx_filter_init(&filter, (const uint8_t[]){0,0,0,0,0,0}));
    assert(!ethernet_rx_filter_init(&filter, broadcast));
    assert(!ethernet_rx_filter_init(&filter, joined));
    assert(ethernet_rx_filter_init(&filter, own));

    set_dst(frame, own);
    assert(ethernet_rx_filter_frame(&filter, frame, 14, ETHERNET_FCS_ABSENT) ==
           ETHERNET_RX_ACCEPT_UNICAST);
    set_dst(frame, other);
    assert(ethernet_rx_filter_frame(&filter, frame, 1514, ETHERNET_FCS_ABSENT) ==
           ETHERNET_RX_DROP_DESTINATION);
    set_dst(frame, broadcast);
    assert(ethernet_rx_filter_frame(&filter, frame, 64, ETHERNET_FCS_ABSENT) ==
           ETHERNET_RX_ACCEPT_BROADCAST);
    set_dst(frame, joined);
    assert(ethernet_rx_filter_frame(&filter, frame, 64, ETHERNET_FCS_ABSENT) ==
           ETHERNET_RX_DROP_DESTINATION);
    assert(ethernet_rx_filter_add_multicast(&filter, joined));
    assert(ethernet_rx_filter_add_multicast(&filter, joined));
    assert(ethernet_rx_filter_frame(&filter, frame, 64, ETHERNET_FCS_ABSENT) ==
           ETHERNET_RX_ACCEPT_MULTICAST);
    set_dst(frame, unjoined);
    assert(ethernet_rx_filter_frame(&filter, frame, 64, ETHERNET_FCS_ABSENT) ==
           ETHERNET_RX_DROP_DESTINATION);

    assert(ethernet_rx_filter_frame(&filter, frame, 14, ETHERNET_FCS_UNKNOWN) ==
           ETHERNET_RX_REJECT_FCS);
    assert(ethernet_rx_filter_frame(&filter, frame, 14, ETHERNET_FCS_PRESENT) ==
           ETHERNET_RX_REJECT_FCS);
    assert(ethernet_rx_filter_frame(&filter, frame, 13, ETHERNET_FCS_ABSENT) ==
           ETHERNET_RX_REJECT_FRAME);
    assert(ethernet_rx_filter_frame(&filter, frame, sizeof frame + 1,
                                    ETHERNET_FCS_ABSENT) == ETHERNET_RX_REJECT_FRAME);
    assert(ethernet_rx_filter_frame(&filter, NULL, 64, ETHERNET_FCS_ABSENT) ==
           ETHERNET_RX_REJECT_FRAME);

    filter.all_multicast = true;
    assert(ethernet_rx_filter_frame(&filter, frame, 64, ETHERNET_FCS_ABSENT) ==
           ETHERNET_RX_ACCEPT_MULTICAST);
    filter.all_multicast = false;
    filter.promiscuous = true;
    assert(ethernet_rx_filter_frame(&filter, frame, 64, ETHERNET_FCS_ABSENT) ==
           ETHERNET_RX_ACCEPT_PROMISCUOUS);
    filter.promiscuous = false;
    filter.multicast_count = ETHERNET_RX_MAX_MULTICAST + 1;
    assert(ethernet_rx_filter_frame(&filter, frame, 64, ETHERNET_FCS_ABSENT) ==
           ETHERNET_RX_REJECT_FRAME);

    assert(ethernet_rx_filter_init(&filter, own));
    for (unsigned i = 0; i < ETHERNET_RX_MAX_MULTICAST; ++i) {
        uint8_t multicast[6] = {1,0,0,0,(uint8_t)(i >> 8),(uint8_t)i};
        assert(ethernet_rx_filter_add_multicast(&filter, multicast));
    }
    assert(!ethernet_rx_filter_add_multicast(&filter, joined));
    assert(!ethernet_rx_filter_add_multicast(&filter, broadcast));
    assert(!ethernet_rx_filter_add_multicast(&filter, own));

    puts("Ethernet RX destination/FCS filter tests passed");
    return 0;
}
