#include "ahci_engine.h"
#include "ahci_control.h"
static bool valid(const struct ahci_engine *e){
    return e && e->memory && e->memory->data && e->device && e->issue.receiver &&
        e->issue.slots>=1 && e->issue.slots<=32 && e->issue.cursor<e->issue.slots &&
        e->issue.current_slot<e->issue.slots && e->issue.generation==e->issue.receiver->generation &&
        e->start==e->command_running && e->receive==e->fis_running && (!e->start || e->receive);
}
static bool base_valid(const struct ahci_engine *e,bool fis,uint64_t address){
    if(!e->issue.receiver->address64)address=(uint32_t)address;
    size_t size=fis?256:1024;
    return !(address&(size-1)) && guest_ptr(e->memory,address,size);
}
bool ahci_engine_init(struct ahci_engine *e,struct ahci_receive *p,struct guest_memory *m,
    struct ata_device *d,unsigned slots){
    if(!e || e->memory || !p || !m || !m->data || !d)return false;
    struct ahci_engine next={.memory=m,.device=d};
    if(!ahci_issue_init(&next.issue,p,slots))return false;
    *e=next;return true;
}
bool ahci_engine_base(struct ahci_engine *e,bool fis,uint64_t address){
    if(!valid(e) || !base_valid(e,fis,address))return false;
    if(fis){
        if(e->receive || e->fis_running)return false;
        e->issue.receiver->fis_base=address;
    }else{
        if(e->start || e->command_running)return false;
        e->issue.receiver->command_list=address;
    }
    return true;
}
bool ahci_engine_reset_registers(struct ahci_engine *e){
    if(!valid(e) || e->issue.receiver->generation==UINT64_MAX)return false;
    struct ahci_receive *r=e->issue.receiver;
    struct ahci_receive next={.generation=r->generation+1,.command_list=r->command_list,
        .fis_base=r->fis_base,.address64=r->address64,.slot=32,.tfd=0x7f,
        .signature=UINT32_MAX,.update_signature=true};
    struct ahci_engine reset={.memory=e->memory,.device=e->device,
        .issue={.receiver=r,.generation=next.generation,.slots=e->issue.slots,
            .cursor=e->issue.slots-1}};
    *r=next;*e=reset;return true;
}
enum ahci_engine_status ahci_engine_base_register(struct ahci_engine *e,bool fis,bool upper,uint32_t value){
    if(!valid(e))return AHCI_ENGINE_INVALID;
    struct ahci_receive *p=e->issue.receiver;
    if(upper && !p->address64)return AHCI_ENGINE_OK;
    if(fis?(e->receive || e->fis_running):(e->start || e->command_running))return AHCI_ENGINE_UNSUPPORTED;
    uint64_t *base=fis?&p->fis_base:&p->command_list;
    if(upper)*base=(*base&UINT64_C(0xffffffff))|((uint64_t)value<<32);
    else *base=(*base&UINT64_C(0xffffffff00000000))|(value&~(fis?255u:1023u));
    return AHCI_ENGINE_OK;
}
enum ahci_engine_status ahci_engine_control(struct ahci_engine *e,const struct ahci_engine_host *h,
    bool start,bool receive){
    if(!valid(e) || !h)return AHCI_ENGINE_INVALID;
    struct ahci_receive *p=e->issue.receiver;
    if(!h->ahci_enabled || (start && !receive))return AHCI_ENGINE_UNSUPPORTED;
    if(e->reset_pending && (e->reset_hardware?start:!start))return AHCI_ENGINE_UNSUPPORTED;
    if(receive!=e->receive && (e->start || e->command_running || p->pio_active || (p->pending && p->running)))
        return AHCI_ENGINE_UNSUPPORTED;
    if(receive && !e->receive && !base_valid(e,true,p->fis_base))return AHCI_ENGINE_UNSUPPORTED;
    if(start && !e->start){
        if(!e->receive || !e->fis_running || !h->link_active || (p->tfd&0x88) || p->pending ||
           p->pio_active || p->slot!=32 || p->fatal_taskfile || !e->device->available ||
           e->device->phase!=ATA_DEVICE_IDLE || !base_valid(e,false,p->command_list) ||
           !base_valid(e,true,p->fis_base))return AHCI_ENGINE_UNSUPPORTED;
        uint64_t clb=p->command_list,fb=p->fis_base;
        if(!p->address64){clb=(uint32_t)clb;fb=(uint32_t)fb;}
        if(clb<fb+256 && fb<clb+1024)return AHCI_ENGINE_UNSUPPORTED;
    }
    if(!start && e->start && !ahci_issue_quiesced_stop(&e->issue))return AHCI_ENGINE_UNSUPPORTED;
    /* No in-flight DMA remains across API calls in this synchronous subset.
     * Running reflects an enabled, validated, operational processing path.
     * Active-work stops are rejected above, never acknowledged as drained. */
    e->start=e->command_running=start;e->receive=e->fis_running=receive;
    return AHCI_ENGINE_OK;
}
struct ahci_engine_view ahci_engine_view(const struct ahci_engine *e){
    if(!valid(e))return (struct ahci_engine_view){AHCI_ENGINE_INVALID,0};
    return (struct ahci_engine_view){AHCI_ENGINE_OK,(e->start?1u:0u)|(e->receive?0x10u:0u)|
        (e->command_running?0x8000u:0u)|(e->fis_running?0x4000u:0u)|(e->issue.current_slot<<8)};
}
enum ahci_receive_result ahci_engine_d2h(struct ahci_engine *e,const uint8_t *fis,size_t size){
    if(!valid(e))return AHCI_RECEIVE_REJECTED;
    return ahci_receive_d2h(e->issue.receiver,e->issue.generation,e->start,fis,size);
}
enum ahci_receive_result ahci_engine_receive(struct ahci_engine *e,const struct ahci_engine_host *h){
    if(!valid(e) || !h)return AHCI_RECEIVE_REJECTED;
    struct ahci_receive *p=e->issue.receiver;
    if(!p->pending)return AHCI_RECEIVE_IGNORED;
    if(!e->receive || !e->fis_running || !h->ahci_enabled || !h->bus_master)return AHCI_RECEIVE_DEFERRED;
    if(p->running && !e->start)return AHCI_RECEIVE_UNSUPPORTED;
    return ahci_receive_publish(p,e->memory,e->issue.generation,true);
}
static struct ahci_issue_gates gates(const struct ahci_engine *e,const struct ahci_engine_host *h){
    return (struct ahci_issue_gates){h->ahci_enabled,e->start&&e->command_running,
        e->receive&&e->fis_running,h->link_active,h->bus_master};
}
bool ahci_engine_issue(struct ahci_engine *e,const struct ahci_engine_host *h,uint32_t bits){
    if(!valid(e) || !h)return false;
    struct ahci_issue_gates g=gates(e,h);return ahci_issue_write(&e->issue,&g,bits);
}
struct ahci_issue_result ahci_engine_step(struct ahci_engine *e,const struct ahci_engine_host *h){
    if(!valid(e) || !h)return (struct ahci_issue_result){AHCI_ISSUE_INVALID,32,AHCI_DMA_READ_REJECTED};
    struct ahci_issue_gates g=gates(e,h);
    struct ahci_issue_result result=ahci_issue_step(&e->issue,&g,e->device,e->memory);
    if(result.status==AHCI_ISSUE_CONTROL_TRANSMITTED){
        e->reset_hardware=false;
        e->reset_pending=e->device->phase==ATA_DEVICE_DIAGNOSTICS;
        e->reset_receiver_generation=e->issue.generation;
        e->reset_device_generation=e->device->generation;
    }
    return result;
}
bool ahci_engine_comreset_release(struct ahci_engine *e,uint64_t rg,uint64_t dg){
    if(!valid(e) || !e->reset_pending || !e->reset_hardware || e->start ||
       rg!=e->reset_receiver_generation || dg!=e->reset_device_generation ||
       rg!=e->issue.receiver->generation || dg!=e->device->generation)return false;
    return ata_device_comreset(e->device,dg,false);
}
enum ahci_reset_progress ahci_engine_reset_progress(struct ahci_engine *e,
    const struct ahci_engine_host *h,enum ahci_reset_interrupt interrupt){
    if(!e || !h || !e->device || !e->issue.receiver)return AHCI_RESET_STOP;
    if(e->reset_pending && (e->reset_receiver_generation!=e->issue.receiver->generation ||
       e->reset_device_generation!=e->device->generation))return AHCI_RESET_STALE;
    if(!valid(e) || interrupt<AHCI_RESET_INTERRUPT_UNKNOWN || interrupt>AHCI_RESET_INTERRUPT_ASSERTED)
        return AHCI_RESET_STOP;
    if(!e->reset_pending)return AHCI_RESET_IDLE;
    if(e->reset_hardware){
        if(e->start)return AHCI_RESET_STOP;
        if(e->device->phase==ATA_DEVICE_HARD_RESET_ASSERTED)return AHCI_RESET_WAIT;
    }else if(!e->start)return AHCI_RESET_WAIT;
    if(!h->ahci_enabled || !h->link_active)return AHCI_RESET_WAIT;
    if(e->device->phase==ATA_DEVICE_DIAGNOSTICS){
        if(!ata_device_run_diagnostics(e->device,e->reset_device_generation))return AHCI_RESET_STOP;
        return AHCI_RESET_DIAGNOSED;
    }
    if(e->device->phase!=ATA_DEVICE_STATUS_PENDING)return AHCI_RESET_STOP;
    if(interrupt==AHCI_RESET_INTERRUPT_UNKNOWN)return AHCI_RESET_NEEDS_INTERRUPT;
    enum ahci_receive_result result=ahci_control_reset_response(e->issue.receiver,e->device,
        e->reset_receiver_generation,e->reset_device_generation,e->start,
        interrupt==AHCI_RESET_INTERRUPT_ASSERTED);
    if(result==AHCI_RECEIVE_BUSY)return AHCI_RESET_WAIT;
    if(result!=AHCI_RECEIVE_ACCEPTED && result!=AHCI_RECEIVE_IGNORED)return AHCI_RESET_STOP;
    e->reset_pending=false;e->reset_hardware=false;return AHCI_RESET_DELIVERED;
}
