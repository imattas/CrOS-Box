#ifndef CROS_E1000_RX_DMA_H
#define CROS_E1000_RX_DMA_H
#include "crosvm.h"
#include <stdbool.h>
struct e1000_rx_ring {
    uint64_t base;
    uint32_t bytes,buffer_size;
    uint16_t head,tail;
};
struct e1000_rx_metadata {
    uint16_t checksum,vlan_tci;
    uint8_t status,errors; /* Actual ingress results; exclude DD/EOP/reserved. */
};
/* Serialized RAM-only DMA, no asynchronous snapshots or descriptor packing.
 * Owner must freeze vCPUs/configuration/RAM for this call and supply an already
 * accepted packet and actual checksum/error results. Source must be disjoint
 * from RAM. enabled/master are actual controller/PCI gates. No IRQ, timers,
 * counters, ingress validation or full reset is implied. Failure is an emulator
 * stop with no changes, not a hardware error completion or a dropped packet.
 * Supported packet lengths: 1..65535 bytes (host scope, not a hardware limit).
 * Aliased buffers/ring, null buffers, already-done owned descriptors and ring
 * exhaustion explicitly reject. No guessed physical recovery semantics. */
bool e1000_rx_dma(struct guest_memory *,struct e1000_rx_ring *,bool enabled,
                  bool master,const uint8_t *,size_t,const struct e1000_rx_metadata *);
#endif
