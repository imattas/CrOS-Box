#include "ahci_issue.h"
#include "ahci_control.h"
#include "ahci_nondata.h"
static bool valid(const struct ahci_issue *q){
    return q && q->receiver && q->slots>=1 && q->slots<=32 && q->cursor<q->slots &&
        q->current_slot<q->slots;
}
static uint32_t mask(const struct ahci_issue *q){
    return q->slots==32?UINT32_MAX:(UINT32_C(1)<<q->slots)-1;
}
bool ahci_issue_init(struct ahci_issue *q,struct ahci_receive *p,unsigned slots){
    if(!q || q->receiver || !p || slots<1 || slots>32 || p->slot!=32 || p->ci ||
       p->pending || p->pio_active)return false;
    *q=(struct ahci_issue){.receiver=p,.generation=p->generation,.slots=slots,.cursor=slots-1};
    return true;
}
bool ahci_issue_write(struct ahci_issue *q,const struct ahci_issue_gates *g,uint32_t bits){
    if(!valid(q) || !g || q->generation!=q->receiver->generation ||
       !g->ahci_enabled || !g->start || (bits&~mask(q)) || (q->receiver->ci&~mask(q)))return false;
    q->receiver->ci|=bits;return true;
}
static struct ahci_issue_result result(enum ahci_issue_status status){
    return (struct ahci_issue_result){status,32,AHCI_DMA_READ_REJECTED};
}
struct ahci_issue_result ahci_issue_step(struct ahci_issue *q,const struct ahci_issue_gates *g,
    struct ata_device *d,struct guest_memory *m){
    if(!valid(q) || !g || !d || !m || !m->data)return result(AHCI_ISSUE_INVALID);
    struct ahci_receive *p=q->receiver;
    if(p->generation!=q->generation)return result(AHCI_ISSUE_STALE);
    if((p->ci&~mask(q)) || p->slot>32)return result(AHCI_ISSUE_INVALID);
    if(!g->ahci_enabled || !g->start || !g->receive || !g->link_active || !g->bus_master)
        return result(AHCI_ISSUE_WAIT);
    if(p->slot!=32 || p->pending || p->pio_active || (p->tfd&0x88))return result(AHCI_ISSUE_WAIT);
    if(!p->ci)return result(AHCI_ISSUE_IDLE);
    unsigned selected=q->cursor;
    for(unsigned n=0;n<q->slots;n++){
        selected=(selected+1)%q->slots;
        if(p->ci&(UINT32_C(1)<<selected))break;
    }
    /* Snapshot selection until the synchronous operation has succeeded. An
     * unsupported transaction leaves the live queue intact for diagnostics. */
    struct ahci_receive next=*p;next.slot=selected;
    struct ahci_command command={0};
    enum ahci_command_status prepared=ahci_command_prepare(&command,m,p->command_list,selected,p->address64);
    if(prepared!=AHCI_COMMAND_OK)
        return (struct ahci_issue_result){AHCI_ISSUE_STOP,selected,
            prepared==AHCI_COMMAND_UNSUPPORTED?AHCI_DMA_READ_UNSUPPORTED:AHCI_DMA_READ_REJECTED};
    if(command.kind==AHCI_FIS_CONTROL){
        /* This serialized subset has no outstanding link/DMA work after the
         * gates above. The actual device transition proves FIS delivery; no
         * diagnostics or D2H completion is implied by this transmission. */
        struct ata_device device=*d;
        enum ahci_control_result transmitted=ahci_control_transmit(&next,&device,&command,true);
        ahci_command_release(&command);
        if(transmitted!=AHCI_CONTROL_ACCEPTED)
            return (struct ahci_issue_result){AHCI_ISSUE_CONTROL_STOP,selected,AHCI_DMA_READ_REJECTED};
        *p=next;*d=device;q->generation=p->generation;q->cursor=selected;q->current_slot=selected;
        return (struct ahci_issue_result){AHCI_ISSUE_CONTROL_TRANSMITTED,selected,AHCI_DMA_READ_REJECTED};
    }
    if(!d->available || d->phase!=ATA_DEVICE_IDLE){
        ahci_command_release(&command);return result(AHCI_ISSUE_WAIT);
    }
    enum ahci_dma_read_status dispatch=(command.command==0x40 || command.command==0x42 || command.command==0xef || command.command==0xc6 ||
        command.command==0xe7 || command.command==0xea || command.command==0x91)?
        ahci_nondata(&next,d,m,&command,q->generation,d->generation):
        command.command==0xec?ahci_identify(&next,d,m,q->generation,d->generation):
        command.command==0xc8?ahci_dma_read28(&next,d,m,q->generation,d->generation):
        command.command==0xca?ahci_dma_write28(&next,d,m,q->generation,d->generation):
        command.command==0x3d?ahci_dma_write_fua(&next,d,m,q->generation,d->generation):
        (command.command==0x20 || command.command==0x30 || command.command==0xc4 || command.command==0xc5)?
            ahci_pio_legacy(&next,d,m,q->generation,d->generation,command.command):
        (command.command==0x29 || command.command==0x39 || command.command==0xce)?
            ahci_pio_multiple(&next,d,m,q->generation,d->generation,command.command):
        command.command==0x35?ahci_dma_write(&next,d,m,q->generation,d->generation):
        command.command==0x24?ahci_pio_read(&next,d,m,q->generation,d->generation):
        command.command==0x34?ahci_pio_write(&next,d,m,q->generation,d->generation):
        ahci_dma_read(&next,d,m,q->generation,d->generation);
    ahci_command_release(&command);
    if(dispatch==AHCI_DMA_READ_BACKEND_PROGRESS_ERROR){
        *p=next;q->cursor=selected;q->current_slot=selected;
        return (struct ahci_issue_result){AHCI_ISSUE_STOP,selected,dispatch};
    }
    if(dispatch==AHCI_DMA_READ_DEVICE_ERROR){
        *p=next;q->cursor=selected;q->current_slot=selected;
        return (struct ahci_issue_result){AHCI_ISSUE_DEVICE_ERROR,selected,dispatch};
    }
    if(dispatch!=AHCI_DMA_READ_COMPLETE)
        return (struct ahci_issue_result){AHCI_ISSUE_STOP,selected,dispatch};
    *p=next;q->cursor=selected;q->current_slot=selected;
    return (struct ahci_issue_result){AHCI_ISSUE_COMPLETE,selected,dispatch};
}
bool ahci_issue_quiesced_stop(struct ahci_issue *q){
    if(!valid(q))return false;
    struct ahci_receive *p=q->receiver;
    /* A fully published, non-busy taskfile error is no longer in-flight work.
     * AHCI 5.3.16.6/6.2.2.1 permits ST-clear recovery without a device reset.
     * Other active slots, unfinished reception and busy devices remain stops. */
    bool failed_idle=p->fatal_taskfile && (p->tfd&1) && !(p->tfd&0x88) &&
        p->slot<q->slots && (p->ci&(UINT32_C(1)<<p->slot));
    if(p->generation!=q->generation || p->generation==UINT64_MAX ||
       (p->slot!=32 && !failed_idle) || (p->fatal_taskfile && !failed_idle) ||
       p->pending || p->pio_active)return false;
    if(!ahci_receive_invalidate(p,p->generation+1))return false;
    p->slot=32;p->fatal_taskfile=false;
    p->ci=0;q->generation=p->generation;q->cursor=q->slots-1;
    q->current_slot=0; /* AHCI 1.3.1 5.3.2.10 P:StartBitCleared: PxCMD.CCS */
    return true;
}
