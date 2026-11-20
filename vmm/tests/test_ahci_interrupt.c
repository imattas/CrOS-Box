#include "ahci_interrupt.h"
#include "ahci_receive.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct trace { unsigned count;uint32_t before[64],after[64];enum ahci_interrupt_change reason[64]; };
static void changed(void *context,uint32_t before,uint32_t after,enum ahci_interrupt_change reason){
    struct trace *t=context;assert(t->count<64 && before!=after);
    t->before[t->count]=before;t->after[t->count]=after;t->reason[t->count++]=reason;
}

int main(void) {
    /* Real D2H publication must precede a completion cause and its IRQ. */
    struct guest_memory m={0};m.size=16384;m.data=calloc(1,m.size);assert(m.data);
    struct ahci_receive rx={.command_list=0x400,.fis_base=0x1000,.tfd=0x80,
        .ci=1,.slot=0,.address64=true};
    uint32_t second=0,high=0;
    uint32_t *sources[32]={&rx.interrupt_status,&second};sources[31]=&high;
    uint32_t masks[32]={0x7dc0007f,0x7dc0007f};masks[31]=0xfdc000ff;
    struct ahci_interrupt irq={0};
    assert(ahci_interrupt_init(&irq,0x80000003,sources,masks));
    struct trace trace={0};
    assert(!ahci_interrupt_observe(&irq,NULL,&trace));
    assert(ahci_interrupt_observe(&irq,changed,&trace));
    assert(!ahci_interrupt_observe(&irq,changed,&trace));
    assert(ahci_interrupt_enable(&irq,0,1));
    assert(ahci_interrupt_enable(&irq,1,0x40000001));
    uint8_t fis[20]={0x34,0x40,0x40};
    assert(ahci_receive_d2h(&rx,0,true,fis,sizeof(fis))==AHCI_RECEIVE_ACCEPTED);
    ahci_interrupt_sync(&irq);
    assert(irq.status==0 && !ahci_interrupt_line(&irq,true,false));
    struct guest_memory inaccessible={0};
    assert(ahci_receive_publish(&rx,&inaccessible,0,true)==AHCI_RECEIVE_DMA_FAULT);
    ahci_interrupt_sync(&irq);
    assert(irq.status==0 && rx.ci==1 && rx.pending);
    assert(trace.count==0);
    assert(ahci_receive_publish(&rx,&m,0,true)==AHCI_RECEIVE_PUBLISHED);
    ahci_interrupt_sync(&irq);
    assert(m.data[0x1040]==0x34 && rx.ci==0 && irq.status==1);
    assert(trace.count==1 && trace.before[0]==0 && trace.after[0]==1 && trace.reason[0]==AHCI_INTERRUPT_SYNC);
    assert(!ahci_interrupt_line(&irq,false,false)); /* GHC.IE masks output only */
    assert(!ahci_interrupt_line(&irq,true,true)); /* PCI interrupt disable */
    assert(ahci_interrupt_line(&irq,true,false));
    ahci_interrupt_ack_global(&irq,1); /* wrong acknowledgment order re-latches */
    assert(irq.status==1 && rx.interrupt_status==1);
    assert(trace.count==3 && trace.before[1]==1 && trace.after[1]==0 && trace.reason[1]==AHCI_INTERRUPT_ACK);
    assert(trace.before[2]==0 && trace.after[2]==1 && trace.reason[2]==AHCI_INTERRUPT_SYNC);

    second=0x40000001;ahci_interrupt_sync(&irq);
    assert(irq.status==3);
    assert(trace.count==4 && trace.before[3]==1 && trace.after[3]==3);
    assert(ahci_interrupt_ack_port(&irq,0,1));
    assert(rx.interrupt_status==0 && irq.status==3); /* global remains sticky */
    ahci_interrupt_ack_global(&irq,1);
    assert(irq.status==2 && ahci_interrupt_line(&irq,true,false));
    assert(trace.count==5 && trace.before[4]==3 && trace.after[4]==2 && trace.reason[4]==AHCI_INTERRUPT_ACK);
    ahci_interrupt_sync(&irq);ahci_interrupt_ack_global(&irq,0);
    assert(trace.count==5); /* No messages from polls or no-op acknowledgments. */
    assert(ahci_interrupt_ack_port(&irq,1,1));
    assert(second==0x40000000); /* unrelated error retained */
    ahci_interrupt_ack_global(&irq,2);assert(irq.status==2);
    assert(ahci_interrupt_enable(&irq,1,0));
    assert(irq.status==2); /* masking does not acknowledge */
    ahci_interrupt_ack_global(&irq,2);
    assert(irq.status==0 && second==0x40000000);
    assert(ahci_interrupt_enable(&irq,1,0x40000000));assert(irq.status==2);
    assert(ahci_interrupt_ack_port(&irq,1,0xffffffff));
    ahci_interrupt_ack_global(&irq,2);assert(irq.status==0);

    /* RO causes require their SError owner; PxIS writes cannot erase them. */
    second=0x00400050;assert(ahci_interrupt_enable(&irq,1,0xffffffff));
    assert(irq.ports[1].enable==0x7dc0007f && irq.status==2);
    assert(ahci_interrupt_ack_port(&irq,1,0xffffffff));assert(second==0x00400050);
    ahci_interrupt_ack_global(&irq,2);assert(irq.status==2);
    second=0;ahci_interrupt_sync(&irq); /* owner clears actual SError sources */
    assert(irq.status==2);ahci_interrupt_ack_global(&irq,2);assert(irq.status==0);

    /* Highest port and optional sources; reserved bits never become enables. */
    high=0x80000080;assert(ahci_interrupt_enable(&irq,31,0xffffffff));
    assert(irq.ports[31].enable==0xfdc000ff && irq.status==0x80000000);
    assert(ahci_interrupt_ack_port(&irq,31,0));assert(high==0x80000080);
    assert(ahci_interrupt_ack_port(&irq,31,0xffffffff));assert(high==0);
    ahci_interrupt_ack_global(&irq,0xffffffff);assert(irq.status==0);

    /* Error publication is not successful command retirement, even without I. */
    rx.tfd=0x80;rx.ci=2;rx.slot=1;fis[1]=0;fis[2]=0x41;fis[3]=4;
    assert(ahci_receive_d2h(&rx,0,true,fis,sizeof(fis))==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_receive_publish(&rx,&m,0,true)==AHCI_RECEIVE_PUBLISHED);
    ahci_interrupt_sync(&irq);
    assert(rx.ci==2 && rx.fatal_taskfile && irq.status==0);
    assert(rx.interrupt_status==0x40000000 && rx.tfd==0x441);
    assert(ahci_interrupt_enable(&irq,0,0x40000000));assert(irq.status==1);
    assert(ahci_interrupt_ack_port(&irq,0,0x40000000));
    ahci_interrupt_ack_global(&irq,1);
    assert(irq.status==0 && rx.ci==2 && rx.fatal_taskfile); /* IRQ ack is not recovery */
    struct ahci_interrupt saved=irq;
    assert(!ahci_interrupt_enable(&irq,2,1));
    assert(!ahci_interrupt_ack_port(&irq,32,1));
    assert(!ahci_interrupt_init(&irq,1,sources,masks));
    assert(!memcmp(&irq,&saved,sizeof(irq)));
    high=1;assert(ahci_interrupt_enable(&irq,31,1));
    unsigned reset_event=trace.count;
    ahci_interrupt_reset_global(&irq);
    assert(!irq.status && trace.count==reset_event+1 && trace.reason[reset_event]==AHCI_INTERRUPT_RESET);
    assert(trace.before[reset_event]==0x80000000 && !trace.after[reset_event]);
    /* Register reset is not source acknowledgment; owner clears the source. */
    high=0;ahci_interrupt_sync(&irq);assert(trace.count==reset_event+1);

    /* Invalid binding must not let one port acknowledge another port's cause. */
    struct ahci_interrupt bad={0},empty={0};
    sources[1]=sources[0];
    assert(!ahci_interrupt_init(&bad,0x80000003,sources,masks));
    assert(!memcmp(&bad,&empty,sizeof(bad)));
    sources[1]=&second;masks[1]|=0x100;
    assert(!ahci_interrupt_init(&bad,0x80000003,sources,masks));
    assert(!memcmp(&bad,&empty,sizeof(bad)));
    free(m.data);
    puts("AHCI interrupt publication, masking and acknowledgment tests passed");return 0;
}
