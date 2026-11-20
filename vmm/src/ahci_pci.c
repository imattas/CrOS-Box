#include "ahci_pci.h"
static bool valid(const struct ahci_pci *p){
    return p && p->hba && ahci_hba_read(p->hba,4,4).status==AHCI_ENGINE_OK && p->abar.size;
}
static enum ahci_pci_status status(enum ahci_engine_status s){
    return s==AHCI_ENGINE_OK?AHCI_PCI_OK:s==AHCI_ENGINE_UNSUPPORTED?AHCI_PCI_UNSUPPORTED:AHCI_PCI_INVALID;
}
static void msi_transition(void *context,uint32_t before,uint32_t after,enum ahci_interrupt_change reason){
    struct ahci_pci *p=context;(void)before;
    if(p->d3hot || reason==AHCI_INTERRUPT_RESET || !after || !p->msi_enable ||
       !p->hba->interrupt_enable || p->msi_failed)return;
    /* Deferred MSI while bus mastering is disabled is not modeled. Stop
     * rather than submit an ungated memory write or drop the notification. */
    if(!(p->command&4) || !p->msi_sink(p->msi_context,p->msi_address,p->msi_data))p->msi_failed=true;
}
bool ahci_pci_bind_msi(struct ahci_pci *p,ahci_pci_msi_sink sink,void *context){
    if(!valid(p) || !sink || p->msi_sink || p->hba->interrupt_enable || p->hba->reset_requested)return false;
    if(!ahci_interrupt_observe(p->hba->irq,msi_transition,p))return false;
    p->msi_sink=sink;p->msi_context=context;return true;
}
bool ahci_pci_msi_failed(const struct ahci_pci *p){return p && p->msi_failed;}
bool ahci_pci_bind_io_window(struct ahci_pci *p,uint16_t base){
    if(!valid(p) || p->io_bound || p->command || p->d3hot || p->msi_failed || (base&31))return false;
    p->io_bound=true;p->io_base=base;p->io_index=0;return true;
}
static bool pcs_access(unsigned offset,unsigned width){
    return (width==1 || width==2) && !(offset&(width-1)) && offset>=0x92 && offset<=0x94-width;
}
bool ahci_pci_bind_pcs_handoff(struct ahci_pci *p,uint8_t allowed){
    if(!valid(p) || p->pcs.initialized || !p->hba->phy_bound || p->command ||
       p->msi_enable || p->msi_failed || p->d3hot || p->hba->reset_requested ||
       p->hba->interrupt_enable || p->hba->irq->status ||
       allowed!=p->hba->irq->implemented || (allowed&~0x3f))return false;
    for(unsigned i=0;i<6;i++)if(p->hba->ports[i]){
        const struct ahci_engine *e=p->hba->ports[i]->engine;
        const struct ahci_receive *r=e->issue.receiver;
        if(e->start || e->receive || e->command_running || e->reset_pending ||
           r->ci || r->slot!=32 || r->pending || r->pio_active || r->fatal_taskfile)return false;
    }
    struct pch_sata_ports next={0};
    if(!pch_sata_ports_init(&next,allowed) ||
       pch_sata_ports_write(&next,allowed)!=PCH_SATA_PORTS_OK)return false;
    p->pcs=next;return true;
}
static bool pcs_observe_current(struct ahci_pci *p,unsigned port,uint64_t generation){
    if(!valid(p) || !p->pcs.initialized || p->d3hot || port>=6 ||
       !p->hba->ports[port] || generation!=p->hba->phy_generation[port])return false;
    uint32_t value;
    if(!sata_phy_status(p->hba->phys[port],&value))return false;
    unsigned det=value&15;
    return pch_sata_ports_observe(&p->pcs,port,p->pcs.generation[port],det==1 || det==3);
}
bool ahci_pci_pcs_observe(struct ahci_pci *p,unsigned port,uint64_t generation){
    return p && !p->msi_failed && pcs_observe_current(p,port,generation);
}
static bool retry_quiescent(const struct ahci_hba *h){
    if(h->reset_requested)return false;
    for(unsigned i=0;i<32;i++)if(h->ports[i]){
        const struct ahci_engine *e=h->ports[i]->engine;const struct ahci_receive *r=e->issue.receiver;
        if(e->start || e->command_running || e->reset_pending || r->ci || r->slot!=32 ||
           r->pending || r->pio_active || r->fatal_taskfile || r->running)return false;
    }
    return true;
}
bool ahci_pci_bind_retry(struct ahci_pci *p,uint64_t interval){
    if(!valid(p) || !p->pcs.initialized || !p->hba->phy_bound || p->retry_interval ||
       interval<SATA_RETRY_MIN_TICKS || p->command || p->d3hot || p->msi_enable ||
       p->msi_failed || p->hba->interrupt_enable || p->hba->irq->status || !retry_quiescent(p->hba))return false;
    if(!pch_sata_ports_bind_retry(&p->pcs))return false;
    p->retry_interval=interval;return true;
}
static enum ahci_pci_status pcs_write(struct ahci_pci *p,unsigned offset,unsigned width,uint32_t value){
    uint32_t mask=width==1?255u:65535u,shift=(offset-0x92)*8;uint16_t old;
    if((value&~mask) || !pch_sata_ports_read(&p->pcs,&old))return AHCI_PCI_UNSUPPORTED;
    uint16_t word=(uint16_t)((old&~(mask<<shift))|(value<<shift));
    struct pch_sata_ports next=p->pcs;
    enum pch_sata_ports_result result=pch_sata_ports_write(&next,word);
    /* An enable change needs PHY/device cancellation and restart ownership.
     * Do not mutate PCS alone and leave a running transport behind it. */
    if(result!=PCH_SATA_PORTS_OK || next.enabled!=p->pcs.enabled)return AHCI_PCI_UNSUPPORTED;
    if(next.retry_enabled!=p->pcs.retry_enabled && !retry_quiescent(p->hba))return AHCI_PCI_UNSUPPORTED;
    p->pcs=next;return AHCI_PCI_OK;
}
bool ahci_pci_bind_capabilities(struct ahci_pci *p,uint32_t gcs){
    if(!valid(p) || p->capabilities_bound || !p->power_bound || !p->wake_bound ||
       !p->io_bound || !p->msi_sink || p->command || p->msi_enable || p->msi_failed ||
       p->d3hot || p->hba->reset_requested || p->hba->interrupt_enable || p->hba->irq->status)return false;
    p->capabilities_bound=true;p->sata_next=0xb0;p->sata_next_written=false;
    p->flr_id=(gcs&0x1000)?9:0x13;return true;
}
static bool capability_access(unsigned offset,unsigned width){
    if((width!=1 && width!=2 && width!=4) || (offset&(width-1)))return false;
    if(offset==0x34 && width==1)return true;
    return (offset>=0x70 && offset<0x74 && width<=0x74-offset) ||
        (offset>=0xa8 && offset<0xb0 && width<=0xb0-offset) ||
        (offset>=0xb0 && offset<0xb3 && width<=0xb3-offset);
}
static uint8_t capability_byte(const struct ahci_pci *p,unsigned offset){
    switch(offset){
    case 0x34:return 0x80;
    case 0x70:return 1;case 0x71:return 0xa8;
    case 0x72:return 3;case 0x73:return 0x40;
    case 0xa8:return 0x12;case 0xa9:return p->sata_next;case 0xaa:return 0x10;
    case 0xac:return 0x48;
    case 0xb0:return p->flr_id;case 0xb2:return 6;
    default:return 0; /* Only the explicitly supported fields reach here. */
    }
}
static enum ahci_pci_status capability_write(struct ahci_pci *p,unsigned offset,unsigned width,uint32_t value){
    if(width<4 && value>>(width*8))return AHCI_PCI_UNSUPPORTED;
    if(offset<=0xa9 && offset+width>0xa9 && !p->sata_next_written){
        p->sata_next=(uint8_t)(value>>((0xa9-offset)*8));p->sata_next_written=true;
    }
    return AHCI_PCI_OK;
}
static bool io_bar_access(unsigned offset,unsigned width){
    return (width==1 || width==2 || width==4) && !(offset&(width-1)) &&
        offset>=0x20 && offset<0x24 && width<=0x24-offset;
}
bool ahci_pci_bind_power(struct ahci_pci *p){
    if(!valid(p) || p->power_bound || p->command || p->msi_enable || p->msi_failed ||
       !p->hba->phy_bound || p->hba->reset_requested || p->hba->interrupt_enable ||
       p->hba->irq->status)return false;
    p->power_bound=true;return true;
}
static bool power_access(unsigned offset,unsigned width){
    return (width==1 || width==2) && !(offset&(width-1)) && offset>=0x74 && offset<=0x76-width;
}
bool ahci_pci_bind_wake(struct ahci_pci *p){
    if(!valid(p) || !p->power_bound || p->wake_bound || p->d3hot || p->command ||
       p->msi_enable || p->msi_failed || p->hba->reset_requested ||
       p->hba->interrupt_enable || p->hba->irq->status)return false;
    p->wake_bound=true;return true;
}
bool ahci_pci_wake_event(struct ahci_pci *p){
    if(!valid(p) || !p->power_bound || !p->wake_bound || !p->d3hot || p->msi_failed)return false;
    p->pme_status=true;return true;
}
bool ahci_pci_pme(const struct ahci_pci *p){
    return valid(p) && p->power_bound && p->wake_bound && p->pme_enable && p->pme_status;
}
static uint32_t power_value(const struct ahci_pci *p){
    return (p->d3hot?11u:8u)|(p->pme_enable?0x100u:0)|(p->pme_status?0x8000u:0);
}
static bool power_quiescent(const struct ahci_hba *h){
    if(h->reset_requested || !h->phy_bound)return false;
    for(unsigned i=0;i<32;i++)if(h->ports[i]){
        const struct ahci_engine *e=h->ports[i]->engine;
        const struct ahci_receive *r=e->issue.receiver;
        if(!h->phys[i]->offline || (h->sctl[i]&15)!=4 || e->start || e->receive ||
           e->command_running || e->reset_pending || r->ci || r->slot!=32 ||
           r->pending || r->pio_active || r->fatal_taskfile)return false;
    }
    return true;
}
static enum ahci_pci_status power_write(struct ahci_pci *p,unsigned offset,unsigned width,uint32_t value){
    uint32_t mask=width==1?255u:65535u,shift=(offset-0x74)*8;
    if(value&~mask)return AHCI_PCI_UNSUPPORTED;
    uint32_t written=value<<shift,next=(power_value(p)&~(mask<<shift))|written;
    /* W1C uses only actually written lanes, not merged readback: a low-byte
     * power-state write must not clear a status bit retained in the high byte. */
    if((next&~UINT32_C(0x810b)) || (next&3)==1 || (next&3)==2 ||
       ((next&0x100) && !p->wake_bound))return AHCI_PCI_UNSUPPORTED;
    bool d3=(next&3)==3;
    if(d3 && !p->d3hot && !power_quiescent(p->hba))return AHCI_PCI_UNSUPPORTED;
    bool resume=p->d3hot && !d3;p->d3hot=d3;
    p->pme_enable=(next&0x100)!=0;
    if(written&0x8000)p->pme_status=false;
    /* Intel 326776-003 5.16.9.2.3: pending interrupt may assert at D0.
     * INTx follows the level query; MSI needs one explicit resume event.
     * A failed delivery latches after the committed power transition. */
    if(resume)msi_transition(p,0,p->hba->irq->status,AHCI_INTERRUPT_SYNC);
    return p->msi_failed?AHCI_PCI_DELIVERY_FAILED:AHCI_PCI_OK;
}
static bool msi_access(unsigned offset,unsigned width){
    return (width==1 || width==2 || width==4) && !(offset&(width-1)) &&
        offset>=0x80 && offset<0x8a && width<=0x8a-offset;
}
static uint8_t msi_byte(const struct ahci_pci *p,unsigned offset){
    if(offset==0x80)return 5;if(offset==0x81)return 0x70;
    if(offset==0x82)return p->msi_enable?1:0;if(offset==0x83)return 0;
    if(offset<0x88)return (uint8_t)(p->msi_address>>((offset-0x84)*8));
    return (uint8_t)(p->msi_data>>((offset-0x88)*8));
}
static enum ahci_pci_status msi_write(struct ahci_pci *p,unsigned offset,unsigned width,uint32_t value){
    if(width<4 && value>>(width*8))return AHCI_PCI_UNSUPPORTED;
    uint32_t address=p->msi_address;uint16_t data=p->msi_data;bool enable=p->msi_enable;
    for(unsigned i=0;i<width;i++){
        unsigned at=offset+i;uint32_t b=(value>>(8*i))&255;
        if(at==0x82)enable=(b&1)!=0;
        else if(at>=0x84 && at<0x88){unsigned shift=(at-0x84)*8;address=(address&~(255u<<shift))|(b<<shift);}
        else if(at>=0x88){unsigned shift=(at-0x88)*8;data=(uint16_t)((data&~(255u<<shift))|(b<<shift));}
    }
    address&=~3u;
    /* Intel 326776-003 14.1.30-31: MSI must not be enabled in legacy
     * operation. HR can clear AE while preserving an already-enabled MSI
     * configuration; that distinct reset path remains valid. */
    if(enable && !p->msi_enable && !p->hba->ahci_enabled)return AHCI_PCI_UNSUPPORTED;
    if(enable!=p->msi_enable && p->hba->irq->status)return AHCI_PCI_UNSUPPORTED;
    if(p->msi_enable && (address!=p->msi_address || data!=p->msi_data))return AHCI_PCI_UNSUPPORTED;
    p->msi_address=address;p->msi_data=data;p->msi_enable=enable;return AHCI_PCI_OK;
}
bool ahci_pci_init(struct ahci_pci *p,struct ahci_hba *h,uint64_t size,uint64_t base){
    if(!p || p->hba || ahci_hba_read(h,4,4).status!=AHCI_ENGINE_OK)return false;
    for(unsigned i=0;i<32;i++)if(h->ports[i] && size<0x100+(i+1)*0x80)return false;
    struct ahci_pci next={.hba=h};
    if(!pci_memory_bar_init(&next.abar,size,base,false,false))return false;
    *p=next;return true;
}
static bool command_access(unsigned offset,unsigned width){
    return (width==1 || width==2) && !(offset&(width-1)) && offset>=4 && offset<=6-width;
}
/* Intel 326776-003 14.1 excludes 30h-33h (reserved); PCI 2.3 6.1
 * requires reserved registers to read zero and discard writes. This is not
 * a policy for unknown implemented registers or reserved bits within them. */
static bool reserved_rom_access(unsigned offset,unsigned width){
    return (width==1 || width==2 || width==4) && !(offset&(width-1)) &&
        offset>=0x30 && offset<0x34 && width<=0x34-offset;
}
static bool legacy_bar_access(unsigned offset,unsigned width){
    return (width==1 || width==2 || width==4) && !(offset&(width-1)) &&
        offset>=0x10 && offset<0x20 && width<=4-(offset&3);
}
static enum ahci_pci_status legacy_bar_write(struct ahci_pci *p,unsigned offset,unsigned width,uint32_t value){
    uint32_t mask=width==4?UINT32_MAX:(UINT32_C(1)<<(width*8))-1;
    if(value&~mask)return AHCI_PCI_UNSUPPORTED;
    unsigned index=(offset-0x10)/4,shift=(offset&3)*8;
    uint32_t next=(((uint32_t)p->legacy_base[index]|1u)&~(mask<<shift))|(value<<shift);
    p->legacy_base[index]=(uint16_t)(next&(index&1?0xfffcu:0xfff8u));
    return AHCI_PCI_OK;
}
static bool status_access(unsigned offset,unsigned width){
    return (width==1 || width==2) && !(offset&(width-1)) && offset>=6 && offset<=8-width;
}
static uint16_t status_value(const struct ahci_pci *p){
    struct ahci_hba_host g={0,false,false};
    bool pending=!p->d3hot && !p->msi_enable && ahci_hba_interrupt(p->hba,&g);
    return (uint16_t)(0x02b0|p->status_errors|(pending?8:0));
}
struct ahci_pci_read ahci_pci_config_read(struct ahci_pci *p,unsigned offset,unsigned width){
    if(!valid(p))return (struct ahci_pci_read){AHCI_PCI_INVALID,0};
    if(p->capabilities_bound && reserved_rom_access(offset,width))return (struct ahci_pci_read){AHCI_PCI_OK,0};
    if(p->capabilities_bound && legacy_bar_access(offset,width))
        return (struct ahci_pci_read){AHCI_PCI_OK,
            (((uint32_t)p->legacy_base[(offset-0x10)/4]|1u)>>((offset&3)*8))&
            (width==4?UINT32_MAX:(UINT32_C(1)<<(width*8))-1)};
    if(p->capabilities_bound && offset==4 && width==4)
        return (struct ahci_pci_read){AHCI_PCI_OK,((uint32_t)status_value(p)<<16)|p->command};
    if(p->capabilities_bound && status_access(offset,width))
        return (struct ahci_pci_read){AHCI_PCI_OK,(status_value(p)>>((offset-6)*8))&(width==1?255u:65535u)};
    if(p->capabilities_bound && capability_access(offset,width)){
        uint32_t value=0;for(unsigned i=0;i<width;i++)value|=(uint32_t)capability_byte(p,offset+i)<<(i*8);
        return (struct ahci_pci_read){AHCI_PCI_OK,value};
    }
    if(p->pcs.initialized && pcs_access(offset,width)){
        uint16_t word;if(!pch_sata_ports_read(&p->pcs,&word))return (struct ahci_pci_read){AHCI_PCI_INVALID,0};
        return (struct ahci_pci_read){AHCI_PCI_OK,(word>>((offset-0x92)*8))&(width==1?255u:65535u)};
    }
    if(p->io_bound && io_bar_access(offset,width))return (struct ahci_pci_read){AHCI_PCI_OK,
        (((uint32_t)p->io_base|1u)>>((offset-0x20)*8))&
        (width==4?UINT32_MAX:(UINT32_C(1)<<(width*8))-1)};
    if(p->power_bound && power_access(offset,width))return (struct ahci_pci_read){AHCI_PCI_OK,
        (power_value(p)>>((offset-0x74)*8))&(width==1?255u:65535u)};
    if(p->msi_sink && msi_access(offset,width)){
        uint32_t value=0;for(unsigned i=0;i<width;i++)value|=(uint32_t)msi_byte(p,offset+i)<<(8*i);
        return (struct ahci_pci_read){AHCI_PCI_OK,value};
    }
    if(command_access(offset,width))return (struct ahci_pci_read){AHCI_PCI_OK,
        (p->command>>((offset-4)*8))&(width==1?255u:65535u)};
    uint32_t value;
    if(offset>=0x24 && offset<0x28 && pci_memory_bar_read(&p->abar,offset-0x24,width,&value))
        return (struct ahci_pci_read){AHCI_PCI_OK,value};
    return (struct ahci_pci_read){AHCI_PCI_UNSUPPORTED,0};
}
static bool stop_all(struct ahci_hba *h){
    struct ahci_engine engines[32];struct ahci_receive receivers[32];
    const struct ahci_engine_host host={true,false,false};
    for(unsigned i=0;i<32;i++)if(h->ports[i]){
        engines[i]=*h->ports[i]->engine;receivers[i]=*engines[i].issue.receiver;
        engines[i].issue.receiver=&receivers[i];
        if(ahci_engine_control(&engines[i],&host,false,engines[i].receive)!=AHCI_ENGINE_OK)return false;
    }
    /* Serialized preflight finished for every port. No device/backend state or
     * IRQ causes are changed by this quiescent stop operation. */
    for(unsigned i=0;i<32;i++)if(h->ports[i]){
        struct ahci_engine *live=h->ports[i]->engine;
        engines[i].issue.receiver=live->issue.receiver;
        *live->issue.receiver=receivers[i];*live=engines[i];
    }
    return true;
}
enum ahci_pci_status ahci_pci_config_write(struct ahci_pci *p,unsigned offset,unsigned width,uint32_t value){
    if(!valid(p))return AHCI_PCI_INVALID;
    if(p->msi_failed)return AHCI_PCI_DELIVERY_FAILED;
    if(p->capabilities_bound && reserved_rom_access(offset,width))
        return width<4 && value>>(width*8)?AHCI_PCI_UNSUPPORTED:AHCI_PCI_OK;
    if(p->capabilities_bound && legacy_bar_access(offset,width))return legacy_bar_write(p,offset,width,value);
    if(p->capabilities_bound && offset==4 && width==4){
        enum ahci_pci_status result=ahci_pci_config_write(p,4,2,value&65535u);
        if(result!=AHCI_PCI_OK)return result;
        p->status_errors&=(uint16_t)~((value>>16)&0xb100u);return AHCI_PCI_OK;
    }
    if(p->capabilities_bound && status_access(offset,width)){
        if(value>>(width*8))return AHCI_PCI_UNSUPPORTED;
        p->status_errors&=(uint16_t)~((value<<((offset-6)*8))&0xb100u);return AHCI_PCI_OK;
    }
    if(p->capabilities_bound && capability_access(offset,width))return capability_write(p,offset,width,value);
    if(p->pcs.initialized && pcs_access(offset,width))return pcs_write(p,offset,width,value);
    if(p->io_bound && io_bar_access(offset,width)){
        uint32_t mask=width==4?UINT32_MAX:(UINT32_C(1)<<(width*8))-1;
        if(value&~mask)return AHCI_PCI_UNSUPPORTED;
        unsigned shift=(offset-0x20)*8;
        uint32_t next=(((uint32_t)p->io_base|1u)&~(mask<<shift))|(value<<shift);
        p->io_base=(uint16_t)(next&0xffe0u);return AHCI_PCI_OK;
    }
    if(p->power_bound && power_access(offset,width))return power_write(p,offset,width,value);
    if(p->msi_sink && msi_access(offset,width))return msi_write(p,offset,width,value);
    if(command_access(offset,width)){
        uint32_t mask=width==1?255u:65535u,shift=(offset-4)*8;
        if(value&~mask)return AHCI_PCI_UNSUPPORTED;
        uint32_t next=(p->command&~(mask<<shift))|(value<<shift);
        if(next&~0x407u)return AHCI_PCI_UNSUPPORTED;
        if(!p->io_bound)next&=~1u; /* No I/O decode without the index window. */
        if((p->command&4) && !(next&4) && !stop_all(p->hba))return AHCI_PCI_UNSUPPORTED;
        p->command=(uint16_t)next;return AHCI_PCI_OK;
    }
    if(offset>=0x24 && offset<0x28 && pci_memory_bar_write(&p->abar,offset-0x24,width,value))return AHCI_PCI_OK;
    return AHCI_PCI_UNSUPPORTED;
}
struct ahci_pci_read ahci_pci_mmio_read(struct ahci_pci *p,uint64_t address,unsigned width){
    if(!valid(p))return (struct ahci_pci_read){AHCI_PCI_INVALID,0};
    if(p->d3hot)return (struct ahci_pci_read){AHCI_PCI_NO_DECODE,0};
    uint64_t offset;
    if(!pci_memory_bar_translate(&p->abar,(p->command&2)!=0,address,width,&offset))
        return (struct ahci_pci_read){AHCI_PCI_NO_DECODE,0};
    struct ahci_port_read r=ahci_hba_read(p->hba,(uint32_t)offset,width);
    return (struct ahci_pci_read){status(r.status),r.value};
}
static struct ahci_hba_host host(const struct ahci_pci *p,uint32_t links){
    return (struct ahci_hba_host){links,!p->d3hot && (p->command&4)!=0,(p->command&0x400)!=0};
}
static enum ahci_pci_status register_write(struct ahci_pci *p,uint32_t links,uint32_t offset,unsigned width,uint32_t value){
    /* Software must disable MSI before voluntarily leaving AHCI mode.
     * HR is a separate lifecycle operation and preserves PCI state. */
    if(offset==4 && width==4 && p->msi_enable && !p->hba->ahci_only &&
       p->hba->ahci_enabled && !(value&UINT32_C(0x80000001)))return AHCI_PCI_UNSUPPORTED;
    if(offset==4 && width==4 && p->msi_enable && !p->hba->interrupt_enable &&
       (value&2) && !(value&1) && p->hba->irq->status)return AHCI_PCI_UNSUPPORTED;
    struct ahci_hba_host g=host(p,links);
    enum ahci_pci_status result=status(ahci_hba_write(p->hba,&g,(uint32_t)offset,width,value));
    return p->msi_failed?AHCI_PCI_DELIVERY_FAILED:result;
}
enum ahci_pci_status ahci_pci_mmio_write(struct ahci_pci *p,uint32_t links,uint64_t address,unsigned width,uint32_t value){
    if(!valid(p))return AHCI_PCI_INVALID;
    if(p->msi_failed)return AHCI_PCI_DELIVERY_FAILED;
    if(p->d3hot)return AHCI_PCI_NO_DECODE;
    uint64_t offset;
    if(!pci_memory_bar_translate(&p->abar,(p->command&2)!=0,address,width,&offset))return AHCI_PCI_NO_DECODE;
    return register_write(p,links,(uint32_t)offset,width,value);
}
static bool io_decode(const struct ahci_pci *p,uint16_t port,unsigned width){
    return p->io_bound && !p->d3hot && (p->command&1) &&
        (width==1 || width==2 || width==4) && port>=p->io_base &&
        (uint32_t)port+width<=(uint32_t)p->io_base+32;
}
struct ahci_pci_read ahci_pci_io_read(struct ahci_pci *p,uint16_t port,unsigned width){
    if(!valid(p))return (struct ahci_pci_read){AHCI_PCI_INVALID,0};
    if(!io_decode(p,port,width))return (struct ahci_pci_read){AHCI_PCI_NO_DECODE,0};
    unsigned offset=port-p->io_base;
    if(width!=4)return (struct ahci_pci_read){AHCI_PCI_UNSUPPORTED,0};
    if(offset==0x10)return (struct ahci_pci_read){AHCI_PCI_OK,p->io_index};
    if(offset!=0x14)return (struct ahci_pci_read){AHCI_PCI_UNSUPPORTED,0};
    struct ahci_port_read r=ahci_hba_read(p->hba,p->io_index,width);
    return (struct ahci_pci_read){status(r.status),r.value};
}
enum ahci_pci_status ahci_pci_io_write(struct ahci_pci *p,uint32_t links,uint16_t port,unsigned width,uint32_t value){
    if(!valid(p))return AHCI_PCI_INVALID;
    if(p->msi_failed)return AHCI_PCI_DELIVERY_FAILED;
    if(!io_decode(p,port,width))return AHCI_PCI_NO_DECODE;
    unsigned offset=port-p->io_base;
    if(width!=4)return AHCI_PCI_UNSUPPORTED;
    if(offset==0x10){p->io_index=(uint16_t)(value&0x7fc);return AHCI_PCI_OK;}
    if(offset!=0x14)return AHCI_PCI_UNSUPPORTED;
    return register_write(p,links,p->io_index,width,value);
}
struct ahci_issue_result ahci_pci_step(struct ahci_pci *p,uint32_t links,unsigned port){
    if(!valid(p))return (struct ahci_issue_result){AHCI_ISSUE_INVALID,32,AHCI_DMA_READ_REJECTED};
    if(p->msi_failed)return (struct ahci_issue_result){AHCI_ISSUE_STOP,32,AHCI_DMA_READ_REJECTED};
    if(port>=32 || !p->hba->ports[port])return (struct ahci_issue_result){AHCI_ISSUE_INVALID,32,AHCI_DMA_READ_REJECTED};
    if(p->d3hot)return (struct ahci_issue_result){AHCI_ISSUE_WAIT,32,AHCI_DMA_READ_REJECTED};
    struct ahci_hba_host g=host(p,links);struct ahci_issue_result result=ahci_hba_step(p->hba,&g,port);
    if(p->msi_failed){result.status=AHCI_ISSUE_STOP;result.dispatch=AHCI_DMA_READ_REJECTED;}
    return result;
}
enum ahci_receive_result ahci_pci_receive(struct ahci_pci *p,unsigned port){
    if(!valid(p) || p->msi_failed)return AHCI_RECEIVE_REJECTED;
    if(port>=32 || !p->hba->ports[port])return AHCI_RECEIVE_REJECTED;
    if(p->d3hot)return AHCI_RECEIVE_DEFERRED;
    struct ahci_hba_host g=host(p,0);enum ahci_receive_result result=ahci_hba_receive(p->hba,&g,port);
    return p->msi_failed?AHCI_RECEIVE_REJECTED:result;
}
bool ahci_pci_interrupt(const struct ahci_pci *p){
    if(!valid(p) || p->d3hot || p->msi_enable)return false;
    struct ahci_hba_host g=host(p,0);return ahci_hba_interrupt(p->hba,&g);
}
enum ahci_reset_progress ahci_pci_reset_progress(struct ahci_pci *p,uint32_t links,
    unsigned port,enum ahci_reset_interrupt interrupt){
    if(!valid(p) || p->msi_failed || port>=32 || !p->hba->ports[port])return AHCI_RESET_STOP;
    if(p->d3hot)return AHCI_RESET_WAIT;
    struct ahci_hba_host g=host(p,links);
    enum ahci_reset_progress result=ahci_hba_reset_progress(p->hba,&g,port,interrupt);
    return p->msi_failed?AHCI_RESET_STOP:result;
}

static bool phy_port(const struct ahci_pci *p,unsigned port){
    return valid(p) && p->hba->phy_bound && port<32 && p->hba->ports[port];
}
static enum sata_phy_result phy_result(struct ahci_pci *p,unsigned port,enum sata_phy_result result){
    /* IRQ delivery can fail after the HBA committed an event. Preserve that
     * state and stop; never retry an external delivery implicitly. */
    if(p->pcs.initialized && (result==SATA_PHY_PROGRESS || result==SATA_PHY_READY || result==SATA_PHY_RESTARTED) &&
       !pcs_observe_current(p,port,p->hba->phy_generation[port]))return SATA_PHY_REJECTED;
    return p->msi_failed?SATA_PHY_REJECTED:result;
}
bool ahci_pci_retry_wait_begin(struct ahci_pci *p,unsigned port,uint64_t generation,enum sata_retry_wait wait){
    return phy_port(p,port) && p->retry_interval && !p->d3hot && !p->msi_failed &&
        ahci_hba_retry_wait_begin(p->hba,port,generation,wait);
}
enum sata_phy_result ahci_pci_phy_step(struct ahci_pci *p,unsigned port,unsigned delivered){
    if(!phy_port(p,port) || delivered>3 || p->msi_failed)return SATA_PHY_REJECTED;
    if(p->d3hot)return SATA_PHY_WAIT;
    return phy_result(p,port,ahci_hba_phy_step(p->hba,port,delivered));
}
enum sata_phy_result ahci_pci_oob_idle(struct ahci_pci *p,unsigned port,uint64_t generation,uint64_t now){
    if(!phy_port(p,port) || !p->retry_interval || p->msi_failed)return SATA_PHY_REJECTED;
    if(p->d3hot)return SATA_PHY_WAIT;
    enum sata_phy_result result=p->pcs.retry_enabled?
        ahci_hba_idle_retry(p->hba,port,generation,now,p->retry_interval):
        ahci_hba_idle_wait(p->hba,port,generation,now);
    return phy_result(p,port,result);
}

bool ahci_pci_report_error(struct ahci_pci *p,enum ahci_pci_error e){
    if(!valid(p) || !p->capabilities_bound || p->d3hot || p->msi_failed)return false;
    uint16_t bit;
    switch(e){case AHCI_PCI_PARITY_ERROR:bit=0x8000;break;
    case AHCI_PCI_MASTER_ABORT:bit=0x2000;break;default:return false;}
    p->status_errors|=bit;return true;
}
