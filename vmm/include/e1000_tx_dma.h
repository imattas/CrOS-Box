#ifndef CROS_E1000_TX_DMA_H
#define CROS_E1000_TX_DMA_H
#include "crosvm.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct e1000_tx_ring {
    uint64_t base;
    uint32_t bytes;
    uint16_t head,tail;
};

typedef bool (*e1000_tx_sink)(void *,const uint8_t *,size_t);

/* Serialized legacy 82540EM transmit-DMA slice.  The sink is the actual
 * owner of packet delivery; a false sink result leaves guest RAM and pointers
 * unchanged.  Descriptors are consumed through EOP and retired with DD only
 * after the complete packet has been accepted. */
bool e1000_tx_dma(struct guest_memory *,struct e1000_tx_ring *,bool enabled,
                  bool master,e1000_tx_sink,void *);
#endif
