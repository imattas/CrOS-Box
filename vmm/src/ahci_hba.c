#include "ahci_hba.h"
static bool valid(const struct ahci_hba *h){
    if(!h || !h->irq || !h->irq->initialized || !h->irq->implemented)return false;
    for(unsigned i=0;i<32;i++){
        struct ahci_port *p=h->ports[i];
        if(!(h->irq->implemented&(UINT32_C(1)<<i))){if(p)return false;continue;}
        if(!p || p->irq!=h->irq || p->index!=i || ahci_port_read(p,0x18,4).status!=AHCI_ENGINE_OK)return false;
        for(unsigned j=0;j<i;j++)if(h->ports[j] &&
            (p->engine==h->ports[j]->engine || p->engine->device==h->ports[j]->engine->device ||
             p->engine->issue.slots!=h->ports[j]->engine->issue.slots ||
             p->engine->issue.receiver->address64!=h->ports[j]->engine->issue.receiver->address64))return false;
    }
    return true;
}
bool ahci_hba_init(struct ahci_hba *h,struct ahci_interrupt *irq,struct ahci_port *const ports[32]){
    if(!h || h->irq || !ports)return false;
    struct ahci_hba next={.irq=irq};
    for(unsigned i=0;i<32;i++)next.ports[i]=ports[i];
    if(!valid(&next))return false;
    *h=next;return true;
}
static struct ahci_port *port_at(struct ahci_hba *h,uint32_t offset){
    if(offset<0x100 || offset>=0x1100)return NULL;
    return h->ports[(offset-0x100)/0x80];
}
bool ahci_hba_reset_registers(struct ahci_hba *h){
    if(!valid(h))return false;
    struct ahci_engine engines[32];struct ahci_receive receivers[32];
    /* Preflight every port on private copies. A late token overflow must not
     * leave earlier ports reset or interrupt causes partially cleared. */
    for(unsigned i=0;i<32;i++)if(h->ports[i]){
        engines[i]=*h->ports[i]->engine;receivers[i]=*engines[i].issue.receiver;
        engines[i].issue.receiver=&receivers[i];
        if(!ahci_engine_reset_registers(&engines[i]))return false;
    }
    for(unsigned i=0;i<32;i++)if(h->ports[i]){
        struct ahci_engine *e=h->ports[i]->engine;
        struct ahci_receive *r=e->issue.receiver;
        *r=receivers[i];engines[i].issue.receiver=r;*e=engines[i];
        h->irq->ports[i].enable=0;
    }
    h->irq->status=0;h->interrupt_enable=false;return true;
}
struct ahci_port_read ahci_hba_read(struct ahci_hba *h,uint32_t offset,unsigned width){
    if(!valid(h))return (struct ahci_port_read){AHCI_ENGINE_INVALID,0};
    if(width!=4 || (offset&3))return (struct ahci_port_read){AHCI_ENGINE_UNSUPPORTED,0};
    switch(offset){
    case 4:return (struct ahci_port_read){AHCI_ENGINE_OK,UINT32_C(0x80000000)|(h->interrupt_enable?2u:0)};
    case 8:return (struct ahci_port_read){AHCI_ENGINE_OK,h->irq->status};
    case 12:return (struct ahci_port_read){AHCI_ENGINE_OK,h->irq->implemented};
    default:break;
    }
    struct ahci_port *p=port_at(h,offset);
    if(!p)return (struct ahci_port_read){AHCI_ENGINE_UNSUPPORTED,0};
    return ahci_port_read(p,(offset-0x100)%0x80,width);
}
static struct ahci_engine_host gates(const struct ahci_hba_host *host,unsigned port){
    return (struct ahci_engine_host){true,(host->active_links&(UINT32_C(1)<<port))!=0,host->bus_master};
}
bool ahci_hba_comreset_begin(struct ahci_hba *h){
    if(!valid(h))return false;
    struct ata_device devices[32];
    for(unsigned i=0;i<32;i++)if(h->ports[i]){
        devices[i]=*h->ports[i]->engine->device;
        if(!ata_device_comreset(&devices[i],devices[i].generation,true))return false;
    }
    /* The register phase already preflights every receiver. No live device
     * changes precede it, and no fallible operation follows its commit. */
    if(!ahci_hba_reset_registers(h))return false;
    for(unsigned i=0;i<32;i++)if(h->ports[i]){
        struct ahci_engine *e=h->ports[i]->engine;
        *e->device=devices[i];e->reset_pending=true;e->reset_hardware=true;
        e->reset_receiver_generation=e->issue.generation;
        e->reset_device_generation=e->device->generation;
    }
    return true;
}
enum ahci_engine_status ahci_hba_write(struct ahci_hba *h,const struct ahci_hba_host *host,
    uint32_t offset,unsigned width,uint32_t value){
    if(!valid(h) || !host)return AHCI_ENGINE_INVALID;
    if(width!=4 || (offset&3))return AHCI_ENGINE_UNSUPPORTED;
    switch(offset){
    case 4:
        /* HR has no implementation: reject the whole transaction atomically.
         * MRSM is RO zero in this pin-only subset; AE is RO one. */
        if((value&1) || (value&~UINT32_C(0x80000007)))return AHCI_ENGINE_UNSUPPORTED;
        ahci_interrupt_sync(h->irq);h->interrupt_enable=(value&2)!=0;return AHCI_ENGINE_OK;
    case 8:ahci_interrupt_ack_global(h->irq,value);return AHCI_ENGINE_OK;
    case 12:return AHCI_ENGINE_OK; /* PI is read only. */
    default:break;
    }
    struct ahci_port *p=port_at(h,offset);
    if(!p)return AHCI_ENGINE_UNSUPPORTED;
    struct ahci_engine_host g=gates(host,p->index);
    return ahci_port_write(p,&g,(offset-0x100)%0x80,width,value);
}
struct ahci_issue_result ahci_hba_step(struct ahci_hba *h,const struct ahci_hba_host *host,unsigned port){
    if(!valid(h) || !host || port>=32 || !h->ports[port])
        return (struct ahci_issue_result){AHCI_ISSUE_INVALID,32,AHCI_DMA_READ_REJECTED};
    struct ahci_engine_host g=gates(host,port);return ahci_port_step(h->ports[port],&g);
}
bool ahci_hba_interrupt(const struct ahci_hba *h,const struct ahci_hba_host *host){
    return valid(h) && host && ahci_interrupt_line(h->irq,h->interrupt_enable,host->pci_interrupt_disabled);
}
