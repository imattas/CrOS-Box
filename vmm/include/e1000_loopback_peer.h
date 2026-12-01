#ifndef CROS_E1000_LOOPBACK_PEER_H
#define CROS_E1000_LOOPBACK_PEER_H
#include "e1000_loopback.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct e1000_loopback_peer {
    struct e1000_loopback *queue;
    uint8_t mac[6];
    uint8_t ip[4];
    unsigned replies;
    unsigned dhcp_replies;
};

bool e1000_loopback_peer_init(struct e1000_loopback_peer *, struct e1000_loopback *,
                              const uint8_t mac[6], const uint8_t ip[4]);
/* Accept a guest Ethernet frame and enqueue a standards-defined ARP or ICMP
 * echo response when addressed to this explicit peer. Unknown frames are
 * accepted without a fabricated response. */
bool e1000_loopback_peer_sink(void *, const uint8_t *, size_t);
#endif
