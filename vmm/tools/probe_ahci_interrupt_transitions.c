/* Observe existing interrupt state, not MSI generation. Sources are synthetic
 * port events. No device execution, guest images, or delivery claims. */
#include "ahci_interrupt.h"
#include <assert.h>
#include <stdio.h>
static void transition(void *context,uint32_t before,uint32_t after,enum ahci_interrupt_change reason){
    unsigned *count=context;(*count)++;
    printf("transition=%u reason=%u before=%08x after=%08x\n",*count,(unsigned)reason,before,after);
}
static void observe(const char *event,const struct ahci_interrupt *h,uint32_t expected){
    assert(h->status==expected);
    printf("%s IS=%08x pin=%u\n",event,h->status,ahci_interrupt_line(h,true,false));
}
int main(void){
    struct ahci_interrupt irq={0};uint32_t causes[2]={0};
    uint32_t *sources[32]={&causes[0],&causes[1]};uint32_t masks[32]={0x7dc0007f,0x7dc0007f};
    assert(ahci_interrupt_init(&irq,3,sources,masks));
    unsigned transitions=0;assert(ahci_interrupt_observe(&irq,transition,&transitions));
    assert(ahci_interrupt_enable(&irq,0,1) && ahci_interrupt_enable(&irq,1,1));
    observe("initial",&irq,0);
    causes[0]=1;ahci_interrupt_sync(&irq);observe("port0",&irq,1);
    causes[1]=1;ahci_interrupt_sync(&irq);observe("port1",&irq,3);
    assert(ahci_interrupt_ack_port(&irq,0,1));
    ahci_interrupt_ack_global(&irq,1);observe("clear-port0",&irq,2);
    assert(ahci_interrupt_ack_port(&irq,1,1));
    ahci_interrupt_ack_global(&irq,2);observe("clear-port1",&irq,0);
    causes[0]=1;ahci_interrupt_sync(&irq);observe("port0-again",&irq,1);
    /* Global acknowledgment alone cannot clear the still-asserted source.
     * Equal final snapshots conceal the clear/reassert inside this call. */
    ahci_interrupt_ack_global(&irq,1);observe("global-only-clear",&irq,1);
    assert(transitions==7);
    return 0;
}
