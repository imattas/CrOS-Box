#include "e1000_tx_completion.h"
bool e1000_tx_complete(struct guest_memory *m,struct e1000_tx_ring *r,bool enabled,
                       bool master,e1000_tx_sink sink,void *ctx,struct e1000_interrupt *irq) {
    if(!r || !irq || !irq->line)return false;
    if(!e1000_tx_dma(m,r,enabled,master,sink,ctx))return false;
    /* A non-empty ring has no completion event; this call is only meaningful
     * when a packet was consumed, so derive the queue-empty indication from
     * the post-DMA pointers. */
    uint32_t causes=1u; /* TXDW */
    if(r->head==r->tail)causes|=2u; /* TXQE */
    return e1000_interrupt_event(irq,causes);
}
