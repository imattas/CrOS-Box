#ifndef CROS_E1000_LOOPBACK_H
#define CROS_E1000_LOOPBACK_H
#include "e1000_rx_completion.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define E1000_LOOPBACK_DEPTH 4u
#define E1000_LOOPBACK_MAX 65535u
struct e1000_loopback {
    uint8_t packets[E1000_LOOPBACK_DEPTH][E1000_LOOPBACK_MAX];
    uint16_t lengths[E1000_LOOPBACK_DEPTH];
    unsigned head,tail,count;
};
bool e1000_loopback_init(struct e1000_loopback *);
bool e1000_loopback_sink(void *,const uint8_t *,size_t);
/* Delivers the oldest accepted packet through the real RX completion path.
 * Failed DMA or interrupt publication leaves the queued packet untouched. */
bool e1000_loopback_receive(struct e1000_loopback *,struct guest_memory *,
                            struct e1000_rx_ring *,bool,bool,
                            const struct e1000_rx_notification *,
                            struct e1000_interrupt *);
#endif
