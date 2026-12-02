#include "e1000_rx_completion.h"
/* Intel 317453006EN rev 4.0, sections 3.2.7.1-3, 13.4.17, 13.4.22,
 * 13.4.32. Only the serialized RDTR=0 path; no invented timer expiration. */
bool e1000_rx_complete(struct guest_memory *m,struct e1000_rx_ring *r,bool enabled,
                       bool master,const uint8_t *packet,size_t length,
                       const struct e1000_rx_metadata *meta,
                       const struct e1000_rx_notification *config,
                       struct e1000_interrupt *irq) {
    if(!r || !config || !irq || !irq->line || config->rdtr ||
       config->rdmts>2 || config->small_packet_size>4095)return false;
    unsigned old_head=r->head;
    if(!e1000_rx_dma(m,r,enabled,master,packet,length,meta))return false;
    /* DMA has validated the ring and completed all data/DD/head publication.
     * No consumer runs inside this batch. Accumulate equality events along
     * the consumed range, including a threshold reached before its final DD. */
    unsigned count=r->bytes/16;
    unsigned before=(r->tail+count-old_head)%count;
    unsigned after=(r->tail+count-r->head)%count;
    unsigned threshold=count>>(config->rdmts+1);
    uint32_t causes=0x80; /* RXT0: new packet stored with RDTR=0 */
    if(before>threshold && after<=threshold)causes|=0x10;
    if(config->small_packet_size && length<=config->small_packet_size)causes|=0x10000;
    /* Binding was preflighted and cannot change in this serialized operation;
     * every emitted bit is supported by the interrupt cause block. */
    return e1000_interrupt_event(irq,causes);
}
