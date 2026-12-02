#ifndef CROS_E1000_RECEIVE_H
#define CROS_E1000_RECEIVE_H
#include "e1000_filter.h"
struct e1000_receive_control {
    struct e1000_address_control address;
    uint16_t vlan_ethertype;
    bool vlan_filter,canonical_filter,canonical_value,vlan_strip;
};
struct e1000_receive_prepared {
    bool passes_filters,vlan_present;
    uint16_t vlan_tci; /* meaningful only when vlan_present (tag stripped) */
    size_t length;
};
/* Address/VLAN stage on an owner-provided packet, excluding preamble and FCS.
 * No CRC/size/error/flow-control checks, receive enable, FIFO, DMA or IRQ.
 * Packet and output must be disjoint. On false both are unchanged. A known
 * filter rejection returns true, leaves packet intact and length unchanged.
 * Successful stripping moves bytes in place; bytes beyond output length are
 * unspecified and must never be DMAed. No descriptor bits are published here. */
bool e1000_receive_prepare(const struct e1000_filter *,
                           const struct e1000_receive_control *,uint8_t *packet,
                           size_t length,size_t capacity,struct e1000_receive_prepared *);
#endif
