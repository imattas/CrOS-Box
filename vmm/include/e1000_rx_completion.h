#ifndef CROS_E1000_RX_COMPLETION_H
#define CROS_E1000_RX_COMPLETION_H
#include "e1000_rx_dma.h"
#include "e1000_interrupt.h"
struct e1000_rx_notification {
    uint32_t rdtr; /* Only zero supported; no FPD command or timed mode. */
    unsigned rdmts; /* Decoded RCTL[9:8]: 0=half, 1=quarter, 2=eighth. */
    unsigned small_packet_size; /* Decoded RSRPD[11:0], zero disables. */
};
/* Same serialized/prepared-packet contract as e1000_rx_dma. Configuration and
 * interrupt binding must stay stable; callbacks cannot reenter or resume vCPUs.
 * No descriptor packing. Causes are published after the complete DMA batch,
 * before resuming vCPUs. No cycle-accurate intermediate interrupt scheduling.
 * Packet length includes precisely the bytes retained after CRC/VLAN stripping.
 * RDTR=0 disables RADV regardless of its value. No timer lifecycle is modeled.
 * False leaves RAM, ring and interrupt state unchanged. */
bool e1000_rx_complete(struct guest_memory *,struct e1000_rx_ring *,bool,bool,
                       const uint8_t *,size_t,const struct e1000_rx_metadata *,
                       const struct e1000_rx_notification *,struct e1000_interrupt *);
#endif
