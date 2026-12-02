#ifndef CROS_E1000_TX_COMPLETION_H
#define CROS_E1000_TX_COMPLETION_H
#include "e1000_tx_dma.h"
#include "e1000_interrupt.h"

/* TXDW is published only after the sink accepts the complete packet. TXQE is
 * additionally published when the ring becomes empty. No timer or retry
 * completion is synthesized. */
bool e1000_tx_complete(struct guest_memory *,struct e1000_tx_ring *,bool,bool,
                       e1000_tx_sink,void *,struct e1000_interrupt *);
#endif
