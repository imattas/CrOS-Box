#include "ahci_hba.h"
static bool mode_quiescent(const struct ahci_hba *h);
static bool valid(const struct ahci_hba *h){
    if(!h || !h->irq || !h->irq->initialized || !h->irq->implemented)return false;
    for(unsigned i=0;i<32;i++){
        struct ahci_port *p=h->ports[i];
        if(!(h->irq->implemented&(UINT32_C(1)<<i))){if(p || h->phys[i])return false;continue;}
        if(!p || p->irq!=h->irq || p->index!=i || ahci_port_read(p,0x18,4).status!=AHCI_ENGINE_OK)return false;
        if(h->phy_bound){
            uint32_t status;
            if(!h->phys[i] || !sata_phy_status(h->phys[i],&status) ||
               h->phys[i]->handshake.generation!=h->phy_generation[i])return false;
            for(unsigned j=0;j<i;j++)if(h->phys[i]==h->phys[j])return false;
        }else if(h->phys[i])return false;
        for(unsigned j=0;j<i;j++)if(h->ports[j] &&
            (p->engine==h->ports[j]->engine || p->engine->device==h->ports[j]->engine->device ||
             p->engine->issue.slots!=h->ports[j]->engine->issue.slots ||
             p->engine->issue.receiver->address64!=h->ports[j]->engine->issue.receiver->address64))return false;
    }
    return true;
}
bool ahci_hba_init(struct ahci_hba *h,struct ahci_interrupt *irq,struct ahci_port *const ports[32]){
    return ahci_hba_init_mode(h,irq,ports,true);
}
bool ahci_hba_init_mode(struct ahci_hba *h,struct ahci_interrupt *irq,struct ahci_port *const ports[32],bool ahci_only){
    if(!h || h->irq || !ports)return false;
    struct ahci_hba next={.irq=irq,.ahci_only=ahci_only,.ahci_enabled=ahci_only};
    for(unsigned i=0;i<32;i++)next.ports[i]=ports[i];
    if(!valid(&next) || (!ahci_only && !mode_quiescent(&next)))return false;
    *h=next;return true;
}
bool ahci_hba_bind_phys(struct ahci_hba *h,struct sata_phy *const phys[32]){
    if(!valid(h) || h->phy_bound || !phys)return false;
    struct ahci_hba next=*h;next.phy_bound=true;
    for(unsigned i=0;i<32;i++){
        next.phys[i]=phys[i];
        if(h->ports[i]){
            struct ahci_engine *e=h->ports[i]->engine;struct ahci_receive *r=e->issue.receiver;
            if(!phys[i] || e->start || e->receive || e->reset_pending || r->ci ||
               r->slot!=32 || r->pending || r->pio_active)return false;
            next.phy_generation[i]=phys[i]->handshake.generation;
        }
    }
    if(!valid(&next))return false;
    *h=next;return true;
}
static struct ahci_port *port_at(struct ahci_hba *h,uint32_t offset){
    if(offset<0x100 || offset>=0x1100)return NULL;
    return h->ports[(offset-0x100)/0x80];
}
bool ahci_hba_reset_registers(struct ahci_hba *h){
    if(!valid(h) || h->reset_requested)return false;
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
        h->serr[i]=0;h->sctl[i]=0;
    }
    ahci_interrupt_reset_global(h->irq);h->interrupt_enable=false;
    h->ahci_enabled=h->ahci_only;return true;
}
struct ahci_port_read ahci_hba_read(struct ahci_hba *h,uint32_t offset,unsigned width){
    if(!valid(h))return (struct ahci_port_read){AHCI_ENGINE_INVALID,0};
    if(width!=4 || (offset&3))return (struct ahci_port_read){AHCI_ENGINE_UNSUPPORTED,0};
    if(!h->ahci_enabled && offset!=4)return (struct ahci_port_read){AHCI_ENGINE_UNSUPPORTED,0};
    switch(offset){
    case 0:
        if(h->phy_bound){
            unsigned highest=0;struct ahci_engine *e=NULL;
            for(unsigned i=0;i<32;i++)if(h->ports[i]){highest=i;e=h->ports[i]->engine;}
            uint32_t cap=0x148000u|highest|((e->issue.slots-1)<<8);
            if(!h->ahci_only)cap&=~UINT32_C(0x40000);
            if(e->issue.receiver->address64)cap|=UINT32_C(0x80000000);
            return (struct ahci_port_read){AHCI_ENGINE_OK,cap};
        }
        return (struct ahci_port_read){AHCI_ENGINE_UNSUPPORTED,0};
    case 4:return (struct ahci_port_read){AHCI_ENGINE_OK,(h->ahci_enabled?UINT32_C(0x80000000):0)|
        (h->interrupt_enable?2u:0)|(h->reset_requested?1u:0)};
    case 8:return (struct ahci_port_read){AHCI_ENGINE_OK,h->irq->status};
    case 12:return (struct ahci_port_read){AHCI_ENGINE_OK,h->irq->implemented};
    case 0x10:case 0x24:
        /* AHCI 1.3.1 3.1.5/3.1.10: fixed virtual layout revision, optional
         * extended capabilities absent. Not a physical HM75 register dump. */
        return (struct ahci_port_read){h->phy_bound?AHCI_ENGINE_OK:AHCI_ENGINE_UNSUPPORTED,
            h->phy_bound && offset==0x10?UINT32_C(0x10301):0};
    default:break;
    }
    struct ahci_port *p=port_at(h,offset);
    if(!p)return (struct ahci_port_read){AHCI_ENGINE_UNSUPPORTED,0};
    if(h->phy_bound && (offset-0x100)%0x80==0x18){
        struct ahci_port_read r=ahci_port_read(p,0x18,width);
        if(r.status==AHCI_ENGINE_OK)r.value|=6; /* SSS=0, CPD=0: SUD/POD RO one. */
        return r;
    }
    if(h->phy_bound && (offset-0x100)%0x80==0x28){
        uint32_t status;if(!sata_phy_status(h->phys[p->index],&status))return (struct ahci_port_read){AHCI_ENGINE_INVALID,0};
        return (struct ahci_port_read){AHCI_ENGINE_OK,status};
    }
    if(h->phy_bound && (offset-0x100)%0x80==0x2c)
        return (struct ahci_port_read){AHCI_ENGINE_OK,h->sctl[p->index]};
    if(h->phy_bound && (offset-0x100)%0x80==0x30)
        return (struct ahci_port_read){AHCI_ENGINE_OK,h->serr[p->index]};
    return ahci_port_read(p,(offset-0x100)%0x80,width);
}
static struct ahci_engine_host gates(const struct ahci_hba *h,const struct ahci_hba_host *host,unsigned port){
    return (struct ahci_engine_host){true,h->phy_bound?sata_phy_ready(h->phys[port]):
        (host->active_links&(UINT32_C(1)<<port))!=0,host->bus_master};
}
bool ahci_hba_comreset_begin(struct ahci_hba *h){
    if(!valid(h) || h->reset_requested)return false;
    struct ata_device devices[32];
    struct sata_phy phys[32];
    for(unsigned i=0;i<32;i++)if(h->ports[i]){
        devices[i]=*h->ports[i]->engine->device;
        if(!ata_device_comreset(&devices[i],devices[i].generation,true))return false;
        if(h->phy_bound){phys[i]=*h->phys[i];if(!sata_phy_restart(&phys[i],phys[i].time))return false;}
    }
    /* The register phase already preflights every receiver. No live device
     * changes precede it, and no fallible operation follows its commit. */
    if(!ahci_hba_reset_registers(h))return false;
    for(unsigned i=0;i<32;i++)if(h->ports[i]){
        struct ahci_engine *e=h->ports[i]->engine;
        *e->device=devices[i];e->reset_pending=true;e->reset_hardware=true;
        e->reset_receiver_generation=e->issue.generation;
        e->reset_device_generation=e->device->generation;
        if(h->phy_bound){*h->phys[i]=phys[i];h->phy_generation[i]=phys[i].handshake.generation;}
    }
    return true;
}
bool ahci_hba_reset_step(struct ahci_hba *h){
    if(!valid(h) || !h->phy_bound || !h->reset_requested)return false;
    for(unsigned i=0;i<32;i++)if(h->ports[i]){
        struct ahci_engine *e=h->ports[i]->engine;
        if(!e->reset_pending || !e->reset_hardware || e->start ||
           e->reset_receiver_generation!=e->issue.receiver->generation ||
           e->reset_device_generation!=e->device->generation)return false;
    }
    h->reset_requested=false;return true;
}
/* AHCI 3.3.11, 5.3.2.14, 10.4.2: port reset has a narrower domain than HR.
 * Only the quiescent stopped path is modeled; never discard unhandled FIFO work. */
static enum ahci_engine_status scontrol(struct ahci_hba *h,unsigned port,uint32_t value){
    struct ahci_engine *e=h->ports[port]->engine;struct ahci_receive *r=e->issue.receiver;
    value&=0xfff; /* Upper fields are RO zero. */
    unsigned det=value&15,old=h->sctl[port]&15;
    if(e->start || e->command_running || (det>1 && det!=4) || ((value>>4)&15)>3 || (value>>8)>7)
        return AHCI_ENGINE_UNSUPPORTED;
    if(e->reset_pending && (e->reset_receiver_generation!=r->generation ||
        e->reset_device_generation!=e->device->generation))return AHCI_ENGINE_INVALID;
    /* DET=0 after offline needs asynchronous re-enable/detection behavior,
     * which is not this model's explicit COMRESET restart path. */
    if(old==4 && det==0)return AHCI_ENGINE_UNSUPPORTED;
    if(det==4 && old!=4){
        /* Only a quiescent port can relinquish its transport here. In-flight
         * reset negation, FIS draining and command abort are separate owners;
         * do not silently discard them or change the ATA device's state. */
        if(e->reset_pending || e->device->phase==ATA_DEVICE_HARD_RESET_ASSERTED ||
           e->device->phase==ATA_DEVICE_RESET_ASSERTED ||
           r->ci || r->slot!=32 || r->pending || r->pio_active || r->fatal_taskfile)
            return AHCI_ENGINE_UNSUPPORTED;
        if(r->generation==UINT64_MAX)return AHCI_ENGINE_INVALID;
        struct sata_phy phy=*h->phys[port];struct ahci_receive receive=*r;uint32_t status;
        if(!sata_phy_status(&phy,&status) ||
           !sata_phy_offline(&phy,h->phy_generation[port],phy.time) ||
           !ahci_receive_invalidate(&receive,receive.generation+1))return AHCI_ENGINE_INVALID;
        *r=receive;*h->phys[port]=phy;e->issue.generation=r->generation;
        h->phy_generation[port]=phy.handshake.generation;
        if(status==0x113){h->serr[port]|=0x10000;r->interrupt_status|=0x400000;}
    }else if(det==1 && old!=1){
        if(r->ci || r->slot!=32 || r->pending || r->pio_active || r->fatal_taskfile)
            return AHCI_ENGINE_UNSUPPORTED;
        if(r->generation==UINT64_MAX)return AHCI_ENGINE_INVALID;
        struct ata_device device=*e->device;struct sata_phy phy=*h->phys[port];
        struct ahci_receive receive=*r;uint32_t status;
        if(!sata_phy_status(&phy,&status) || !ata_device_comreset(&device,device.generation,true) ||
           !sata_phy_restart(&phy,phy.time) || !sata_phy_hold_reset(&phy,phy.handshake.generation,true) ||
           !ahci_receive_invalidate(&receive,receive.generation+1))return AHCI_ENGINE_INVALID;
        receive.tfd=(receive.tfd&~UINT32_C(0xff))|0x7f;receive.update_signature=true;
        *r=receive;*e->device=device;*h->phys[port]=phy;
        e->issue.generation=r->generation;e->reset_pending=true;e->reset_hardware=true;
        e->reset_receiver_generation=r->generation;e->reset_device_generation=device.generation;
        h->phy_generation[port]=phy.handshake.generation;
        if(status==0x113){h->serr[port]|=0x10000;r->interrupt_status|=0x400000;}
    }else if(det==0 && old==1){
        if(!e->reset_pending || !e->reset_hardware ||
           !sata_phy_hold_reset(h->phys[port],h->phy_generation[port],false))return AHCI_ENGINE_INVALID;
    }
    h->sctl[port]=value;ahci_interrupt_sync(h->irq);return AHCI_ENGINE_OK;
}

static bool mode_quiescent(const struct ahci_hba *h){
    if(h->irq->status)return false;
    for(unsigned i=0;i<32;i++)if(h->ports[i]){
        const struct ahci_engine *e=h->ports[i]->engine;
        const struct ahci_receive *r=e->issue.receiver;
        if(e->start || e->receive || e->command_running || e->reset_pending ||
           r->ci || r->slot!=32 || r->pending || r->pio_active || r->fatal_taskfile ||
           r->interrupt_status)return false;
    }
    return true;
}
enum ahci_engine_status ahci_hba_write(struct ahci_hba *h,const struct ahci_hba_host *host,
    uint32_t offset,unsigned width,uint32_t value){
    if(!valid(h) || !host)return AHCI_ENGINE_INVALID;
    if(width!=4 || (offset&3))return AHCI_ENGINE_UNSUPPORTED;
    if(!h->ahci_enabled && offset!=4)return AHCI_ENGINE_UNSUPPORTED;
    if(h->reset_requested && offset!=4)return AHCI_ENGINE_UNSUPPORTED;
    switch(offset){
    case 0:case 0x10:case 0x24: /* Bound CAP/VS/CAP2 are read-only. */
        return h->phy_bound?AHCI_ENGINE_OK:AHCI_ENGINE_UNSUPPORTED;
    case 4:
        /* MRSM is RO zero; the default AHCI-only subset fixes AE at one. */
        if(value&~UINT32_C(0x80000007))return AHCI_ENGINE_UNSUPPORTED;
        if(h->reset_requested){
            /* HR is RW1: zero cannot cancel it, repeated one is not a new
             * transition. Programming IE during reset is not modeled. */
            return ((value&2) || (!h->ahci_only && (value&UINT32_C(0x80000000))))?
                AHCI_ENGINE_UNSUPPORTED:AHCI_ENGINE_OK;
        }
        if(value&1){
            if(!h->phy_bound)return AHCI_ENGINE_UNSUPPORTED;
            if(!ahci_hba_comreset_begin(h))return AHCI_ENGINE_INVALID;
            h->reset_requested=true;return AHCI_ENGINE_OK;
        }
        if(!h->ahci_only && !(value&UINT32_C(0x80000000))){
            if((value&2) || (h->ahci_enabled && !mode_quiescent(h)))return AHCI_ENGINE_UNSUPPORTED;
        }
        h->ahci_enabled=h->ahci_only || (value&UINT32_C(0x80000000))!=0;
        ahci_interrupt_sync(h->irq);h->interrupt_enable=(value&2)!=0;return AHCI_ENGINE_OK;
    case 8:ahci_interrupt_ack_global(h->irq,value);return AHCI_ENGINE_OK;
    case 12:return AHCI_ENGINE_OK; /* PI is read only. */
    default:break;
    }
    struct ahci_port *p=port_at(h,offset);
    if(!p)return AHCI_ENGINE_UNSUPPORTED;
    if(h->phy_bound && (offset-0x100)%0x80==0x2c)return scontrol(h,p->index,value);
    if(h->phy_bound && (offset-0x100)%0x80==0x28)return AHCI_ENGINE_OK;
    if(h->phy_bound && (offset-0x100)%0x80==0x30){
        /* PCS/PRCS directly reflect SError X/N; PxIS writes cannot clear them.
         * Preserve the global latch until its own W1C acknowledgment. */
        ahci_interrupt_sync(h->irq);
        h->serr[p->index]&=~value;
        uint32_t *is=h->irq->ports[p->index].status;
        if(!(h->serr[p->index]&UINT32_C(0x4000000)))*is&=~UINT32_C(0x40);
        if(!(h->serr[p->index]&UINT32_C(0x10000)))*is&=~UINT32_C(0x400000);
        ahci_interrupt_sync(h->irq);return AHCI_ENGINE_OK;
    }
    struct ahci_engine_host g=gates(h,host,p->index);
    if(h->phy_bound && (offset-0x100)%0x80==0x18){
        /* AHCI 3.3.7: ICC Active is a no-op when already active; outside
         * L_IDLE/L_NoCommPower the write has no effect. This PHY models only
         * OOB/negotiation and active operation, never low-power states.
         * Other requests remain unsupported, without changing ST/FRE. */
        if((value>>28)>1)return AHCI_ENGINE_UNSUPPORTED;
        value&=~UINT32_C(0x10000006); /* ICC consumed; SUD/POD are read-only. */
    }
    return ahci_port_write(p,&g,(offset-0x100)%0x80,width,value);
}
struct ahci_issue_result ahci_hba_step(struct ahci_hba *h,const struct ahci_hba_host *host,unsigned port){
    if(!valid(h) || !host || port>=32 || !h->ports[port])
        return (struct ahci_issue_result){AHCI_ISSUE_INVALID,32,AHCI_DMA_READ_REJECTED};
    if(h->reset_requested || !h->ahci_enabled)return (struct ahci_issue_result){AHCI_ISSUE_WAIT,32,AHCI_DMA_READ_REJECTED};
    struct ahci_engine_host g=gates(h,host,port);return ahci_port_step(h->ports[port],&g);
}
enum sata_phy_result ahci_hba_phy_step(struct ahci_hba *h,unsigned port,unsigned delivered){
    if(!valid(h) || !h->phy_bound || port>=32 || !h->ports[port])return SATA_PHY_REJECTED;
    if(h->reset_requested)return SATA_PHY_WAIT;
    if(h->phys[port]->offline)return delivered<=3?SATA_PHY_WAIT:SATA_PHY_REJECTED;
    struct ahci_engine *e=h->ports[port]->engine;
    if(!e->reset_pending || !e->reset_hardware || e->start)return SATA_PHY_UNSUPPORTED;
    if(e->reset_receiver_generation!=e->issue.receiver->generation ||
       e->reset_device_generation!=e->device->generation)return SATA_PHY_REJECTED;
    struct sata_phy phy=*h->phys[port];struct ata_device device=*e->device;
    uint32_t old_status,new_status;
    if(!sata_phy_status(&phy,&old_status))return SATA_PHY_REJECTED;
    enum sata_handshake_phase before=phy.handshake.phase;
    enum sata_phy_result result=sata_phy_step(&phy,h->phy_generation[port],delivered);
    /* A retry needs a new port/device reset domain, not a silent PHY-only reset. */
    if(result==SATA_PHY_RESTARTED)return SATA_PHY_UNSUPPORTED;
    if(result!=SATA_PHY_PROGRESS && result!=SATA_PHY_READY)return result;
    if(before==SATA_HANDSHAKE_RESET && phy.handshake.phase==SATA_HANDSHAKE_INIT){
        struct ahci_engine engine=*e;engine.device=&device;
        if(!ahci_engine_comreset_release(&engine,e->reset_receiver_generation,e->reset_device_generation))
            return SATA_PHY_REJECTED;
    }
    if(!sata_phy_status(&phy,&new_status))return SATA_PHY_REJECTED;
    *h->phys[port]=phy;*e->device=device;
    /* AHCI 1.3.1 5.3.2.4 and 7.3: a qualified COMINIT makes the
     * taskfile busy; connection and PhyRdy events latch independently. */
    uint32_t *is=h->irq->ports[port].status;
    if((old_status&15)==0 && (new_status&15)==1){
        e->issue.receiver->tfd=(e->issue.receiver->tfd&~UINT32_C(0xff))|0xff;
        h->serr[port]|=UINT32_C(0x4000000);*is|=UINT32_C(0x40);
    }
    if((old_status==0x113)!=(new_status==0x113)){
        h->serr[port]|=UINT32_C(0x10000);*is|=UINT32_C(0x400000);
    }
    ahci_interrupt_sync(h->irq);return result;
}
enum ahci_reset_progress ahci_hba_reset_progress(struct ahci_hba *h,const struct ahci_hba_host *host,
    unsigned port,enum ahci_reset_interrupt interrupt){
    if(!valid(h) || !host || port>=32 || !h->ports[port])return AHCI_RESET_STOP;
    if(h->reset_requested || !h->ahci_enabled)return AHCI_RESET_WAIT;
    struct ahci_engine_host g=gates(h,host,port);
    enum ahci_reset_progress result=ahci_engine_reset_progress(h->ports[port]->engine,&g,interrupt);
    ahci_interrupt_sync(h->irq);return result;
}
enum ahci_receive_result ahci_hba_receive(struct ahci_hba *h,const struct ahci_hba_host *host,unsigned port){
    if(!valid(h) || !host || port>=32 || !h->ports[port])return AHCI_RECEIVE_REJECTED;
    if(h->reset_requested || !h->ahci_enabled)return AHCI_RECEIVE_DEFERRED;
    struct ahci_engine_host g=gates(h,host,port);
    return ahci_port_receive(h->ports[port],&g);
}
bool ahci_hba_interrupt(const struct ahci_hba *h,const struct ahci_hba_host *host){
    return valid(h) && host && h->ahci_enabled && ahci_interrupt_line(h->irq,h->interrupt_enable,host->pci_interrupt_disabled);
}

static bool retry_owned(const struct ahci_hba *h,unsigned port,uint64_t generation){
    if(!valid(h) || !h->phy_bound || port>=32 || !h->ports[port] || h->reset_requested ||
       generation!=h->phy_generation[port] || (h->sctl[port]&15)!=0 || h->phys[port]->offline)return false;
    const struct ahci_engine *e=h->ports[port]->engine;
    return e->reset_pending && e->reset_hardware && !e->start && !e->command_running &&
        e->reset_receiver_generation==e->issue.receiver->generation &&
        e->reset_device_generation==e->device->generation && !e->device->available &&
        (e->device->phase==ATA_DEVICE_DIAGNOSTICS || e->device->phase==ATA_DEVICE_HARD_RESET_ASSERTED);
}
bool ahci_hba_retry_wait_begin(struct ahci_hba *h,unsigned port,uint64_t generation,enum sata_retry_wait wait){
    return retry_owned(h,port,generation) &&
        sata_handshake_retry_begin(&h->phys[port]->handshake,generation,wait);
}
enum sata_phy_result ahci_hba_idle_retry(struct ahci_hba *h,unsigned port,uint64_t generation,uint64_t now,uint64_t interval){
    if(!retry_owned(h,port,generation))return SATA_PHY_REJECTED;
    struct ahci_engine *e=h->ports[port]->engine;struct ahci_receive *r=e->issue.receiver;
    if(r->ci || r->slot!=32 || r->pending || r->pio_active || r->fatal_taskfile || r->running)
        return SATA_PHY_UNSUPPORTED;
    struct sata_phy phy=*h->phys[port];
    if(!sata_phy_idle(&phy,generation,now))return SATA_PHY_REJECTED;
    enum sata_retry_status due=sata_handshake_retry_status(&phy.handshake,generation,interval);
    if(due==SATA_RETRY_INVALID)return SATA_PHY_REJECTED;
    if(due==SATA_RETRY_INACTIVE)return SATA_PHY_UNSUPPORTED;
    if(due==SATA_RETRY_WAIT){*h->phys[port]=phy;return SATA_PHY_WAIT;}
    struct ata_device device=*e->device;struct ahci_receive receive=*r;
    if(receive.generation==UINT64_MAX || !ata_device_comreset(&device,device.generation,true) ||
       !sata_phy_restart(&phy,phy.time) ||
       !ahci_receive_invalidate(&receive,receive.generation+1))return SATA_PHY_REJECTED;
    /* Optional recovery enters HP1 and immediately leaves for HP2 because
     * no higher-layer reset is asserted. COMRESET transmission follows that
     * departure (Table51 note3). Device release still requires clocked OOB. */
    if(!sata_handshake_retry_begin(&phy.handshake,phy.handshake.generation,SATA_RETRY_COMINIT))
        return SATA_PHY_REJECTED;
    receive.tfd=(receive.tfd&~UINT32_C(0xff))|0x7f;receive.update_signature=true;
    *r=receive;*e->device=device;*h->phys[port]=phy;
    e->issue.generation=r->generation;e->reset_receiver_generation=r->generation;
    e->reset_device_generation=device.generation;h->phy_generation[port]=phy.handshake.generation;
    return SATA_PHY_RESTARTED;
}

enum sata_phy_result ahci_hba_idle_wait(struct ahci_hba *h,unsigned port,uint64_t generation,uint64_t now){
    if(!retry_owned(h,port,generation))return SATA_PHY_REJECTED;
    const struct ahci_receive *r=h->ports[port]->engine->issue.receiver;
    if(r->ci || r->slot!=32 || r->pending || r->pio_active || r->fatal_taskfile || r->running)
        return SATA_PHY_UNSUPPORTED;
    struct sata_phy phy=*h->phys[port];
    if(!sata_phy_idle(&phy,generation,now))return SATA_PHY_REJECTED;
    *h->phys[port]=phy;return SATA_PHY_WAIT;
}
