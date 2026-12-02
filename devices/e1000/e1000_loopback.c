#include "e1000_loopback.h"
#include <string.h>
bool e1000_loopback_init(struct e1000_loopback *l) {
    if(!l)return false;*l=(struct e1000_loopback){0};return true;
}
bool e1000_loopback_sink(void *ctx,const uint8_t *packet,size_t n) {
    struct e1000_loopback *l=ctx;
    if(!l || !packet || n==0 || n>E1000_LOOPBACK_MAX || l->count==E1000_LOOPBACK_DEPTH)return false;
    memcpy(l->packets[l->tail],packet,n);l->lengths[l->tail]=(uint16_t)n;
    l->tail=(l->tail+1)%E1000_LOOPBACK_DEPTH;l->count++;return true;
}
bool e1000_loopback_receive(struct e1000_loopback *l,struct guest_memory *m,
                            struct e1000_rx_ring *r,bool enabled,bool master,
                            const struct e1000_rx_notification *config,
                            struct e1000_interrupt *irq) {
    if(!l || !l->count)return false;
    unsigned slot=l->head; /* Untagged Ethernet frame: DD/EOP are published by RX DMA. */
    struct e1000_rx_metadata meta={0,0,0,0};
    if(!e1000_rx_complete(m,r,enabled,master,l->packets[slot],l->lengths[slot],
                          &meta,config,irq))return false;
    l->head=(l->head+1)%E1000_LOOPBACK_DEPTH;l->count--;return true;
}
