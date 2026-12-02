#include "ahci_port.h"
static bool valid(const struct ahci_port *p){
    return p && p->engine && ahci_engine_view(p->engine).status==AHCI_ENGINE_OK &&
        p->irq && p->irq->initialized && p->index<32 &&
        (p->irq->implemented&(UINT32_C(1)<<p->index)) &&
        p->irq->ports[p->index].status==&p->engine->issue.receiver->interrupt_status;
}
struct ahci_port_read ahci_port_read(struct ahci_port *p,uint32_t offset,unsigned width){
    if(!valid(p))return (struct ahci_port_read){AHCI_ENGINE_INVALID,0};
    if(width!=4 || (offset&3))return (struct ahci_port_read){AHCI_ENGINE_UNSUPPORTED,0};
    struct ahci_receive *r=p->engine->issue.receiver;uint32_t v;
    switch(offset){
    case 0:v=(uint32_t)r->command_list&~1023u;break;
    case 4:v=r->address64?(uint32_t)(r->command_list>>32):0;break;
    case 8:v=(uint32_t)r->fis_base&~255u;break;
    case 12:v=r->address64?(uint32_t)(r->fis_base>>32):0;break;
    case 0x10:v=r->interrupt_status;break;
    case 0x14:v=p->irq->ports[p->index].enable;break;
    case 0x18:v=ahci_engine_view(p->engine).command;break;
    case 0x20:v=r->tfd;break;
    case 0x24:v=r->signature;break;
    case 0x38:v=r->ci;break;
    default:return (struct ahci_port_read){AHCI_ENGINE_UNSUPPORTED,0};
    }
    return (struct ahci_port_read){AHCI_ENGINE_OK,v};
}
enum ahci_engine_status ahci_port_write(struct ahci_port *p,const struct ahci_engine_host *h,
    uint32_t offset,unsigned width,uint32_t value){
    if(!valid(p) || !h)return AHCI_ENGINE_INVALID;
    if(width!=4 || (offset&3))return AHCI_ENGINE_UNSUPPORTED;
    switch(offset){
    case 0:case 4:case 8:case 12:
        return ahci_engine_base_register(p->engine,(offset&8)!=0,(offset&4)!=0,value);
    case 0x10:return ahci_interrupt_ack_port(p->irq,p->index,value)?AHCI_ENGINE_OK:AHCI_ENGINE_INVALID;
    case 0x14:return ahci_interrupt_enable(p->irq,p->index,value)?AHCI_ENGINE_OK:AHCI_ENGINE_INVALID;
    case 0x18:
        /* ST/FRE writable; CR/FR/CCS read only. Unimplemented requested bits
         * stop explicitly, pending an actual capability/behavior model. */
        if(value&~UINT32_C(0xdf11))return AHCI_ENGINE_UNSUPPORTED;
        return ahci_engine_control(p->engine,h,(value&1)!=0,(value&0x10)!=0);
    case 0x20:case 0x24:return AHCI_ENGINE_OK;
    case 0x38:return ahci_engine_issue(p->engine,h,value)?AHCI_ENGINE_OK:AHCI_ENGINE_UNSUPPORTED;
    default:return AHCI_ENGINE_UNSUPPORTED;
    }
}
struct ahci_issue_result ahci_port_step(struct ahci_port *p,const struct ahci_engine_host *h){
    if(!valid(p))return (struct ahci_issue_result){AHCI_ISSUE_INVALID,32,AHCI_DMA_READ_REJECTED};
    struct ahci_issue_result result=ahci_engine_step(p->engine,h);
    ahci_interrupt_sync(p->irq);return result;
}
enum ahci_receive_result ahci_port_receive(struct ahci_port *p,const struct ahci_engine_host *h){
    if(!valid(p))return AHCI_RECEIVE_REJECTED;
    enum ahci_receive_result result=ahci_engine_receive(p->engine,h);
    ahci_interrupt_sync(p->irq);return result;
}
