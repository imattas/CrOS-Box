#include "ahci_pci.h"
static bool valid(const struct ahci_pci *p){
    return p && p->hba && ahci_hba_read(p->hba,4,4).status==AHCI_ENGINE_OK && p->abar.size;
}
static enum ahci_pci_status status(enum ahci_engine_status s){
    return s==AHCI_ENGINE_OK?AHCI_PCI_OK:s==AHCI_ENGINE_UNSUPPORTED?AHCI_PCI_UNSUPPORTED:AHCI_PCI_INVALID;
}
bool ahci_pci_init(struct ahci_pci *p,struct ahci_hba *h,uint64_t size,uint64_t base){
    if(!p || p->hba || ahci_hba_read(h,12,4).status!=AHCI_ENGINE_OK)return false;
    for(unsigned i=0;i<32;i++)if(h->ports[i] && size<0x100+(i+1)*0x80)return false;
    struct ahci_pci next={.hba=h};
    if(!pci_memory_bar_init(&next.abar,size,base,false,false))return false;
    *p=next;return true;
}
static bool command_access(unsigned offset,unsigned width){
    return (width==1 || width==2) && !(offset&(width-1)) && offset>=4 && offset<=6-width;
}
struct ahci_pci_read ahci_pci_config_read(struct ahci_pci *p,unsigned offset,unsigned width){
    if(!valid(p))return (struct ahci_pci_read){AHCI_PCI_INVALID,0};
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
    if(command_access(offset,width)){
        uint32_t mask=width==1?255u:65535u,shift=(offset-4)*8;
        if(value&~mask)return AHCI_PCI_UNSUPPORTED;
        uint32_t next=(p->command&~(mask<<shift))|(value<<shift);
        if(next&~0x407u)return AHCI_PCI_UNSUPPORTED;
        next&=~1u; /* No legacy I/O engine in the explicit AHCI-only subset. */
        if((p->command&4) && !(next&4) && !stop_all(p->hba))return AHCI_PCI_UNSUPPORTED;
        p->command=(uint16_t)next;return AHCI_PCI_OK;
    }
    if(offset>=0x24 && offset<0x28 && pci_memory_bar_write(&p->abar,offset-0x24,width,value))return AHCI_PCI_OK;
    return AHCI_PCI_UNSUPPORTED;
}
struct ahci_pci_read ahci_pci_mmio_read(struct ahci_pci *p,uint64_t address,unsigned width){
    if(!valid(p))return (struct ahci_pci_read){AHCI_PCI_INVALID,0};
    uint64_t offset;
    if(!pci_memory_bar_translate(&p->abar,(p->command&2)!=0,address,width,&offset))
        return (struct ahci_pci_read){AHCI_PCI_NO_DECODE,0};
    struct ahci_port_read r=ahci_hba_read(p->hba,(uint32_t)offset,width);
    return (struct ahci_pci_read){status(r.status),r.value};
}
static struct ahci_hba_host host(const struct ahci_pci *p,uint32_t links){
    return (struct ahci_hba_host){links,(p->command&4)!=0,(p->command&0x400)!=0};
}
enum ahci_pci_status ahci_pci_mmio_write(struct ahci_pci *p,uint32_t links,uint64_t address,unsigned width,uint32_t value){
    if(!valid(p))return AHCI_PCI_INVALID;
    uint64_t offset;
    if(!pci_memory_bar_translate(&p->abar,(p->command&2)!=0,address,width,&offset))return AHCI_PCI_NO_DECODE;
    struct ahci_hba_host g=host(p,links);return status(ahci_hba_write(p->hba,&g,(uint32_t)offset,width,value));
}
struct ahci_issue_result ahci_pci_step(struct ahci_pci *p,uint32_t links,unsigned port){
    if(!valid(p))return (struct ahci_issue_result){AHCI_ISSUE_INVALID,32,AHCI_DMA_READ_REJECTED};
    struct ahci_hba_host g=host(p,links);return ahci_hba_step(p->hba,&g,port);
}
enum ahci_receive_result ahci_pci_receive(struct ahci_pci *p,unsigned port){
    if(!valid(p))return AHCI_RECEIVE_REJECTED;
    struct ahci_hba_host g=host(p,0);return ahci_hba_receive(p->hba,&g,port);
}
bool ahci_pci_interrupt(const struct ahci_pci *p){
    if(!valid(p))return false;
    struct ahci_hba_host g=host(p,0);return ahci_hba_interrupt(p->hba,&g);
}
