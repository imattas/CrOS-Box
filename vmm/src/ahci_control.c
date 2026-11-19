#include "ahci_control.h"

enum ahci_receive_result ahci_control_reset_response(struct ahci_receive *p,struct ata_device *d,
    uint64_t receiver_generation,uint64_t device_generation,bool running,bool interrupt_asserted){
    if(!p || !d || p->generation!=receiver_generation)return AHCI_RECEIVE_REJECTED;
    struct ata_device_reset_frame frame=ata_device_reset_frame(d,device_generation,interrupt_asserted);
    if(!frame.valid)return AHCI_RECEIVE_REJECTED;
    /* Preflight retirement locally. No failure may occur after FIFO ownership
     * has transferred. There is no backend/DMA operation in this transition. */
    struct ata_device next=*d;
    if(!ata_device_accept_reset(&next,device_generation))return AHCI_RECEIVE_REJECTED;
    enum ahci_receive_result result=ahci_receive_d2h(p,receiver_generation,running,frame.bytes,20);
    if(result==AHCI_RECEIVE_ACCEPTED || result==AHCI_RECEIVE_IGNORED)*d=next;
    return result;
}

enum ahci_control_result ahci_control_transmit(struct ahci_receive *p,struct ata_device *d,
    const struct ahci_command *c,bool link_quiescent) {
    if(!p || !d || !c || !c->prepared)return AHCI_CONTROL_REJECTED;
    if(c->kind!=AHCI_FIS_CONTROL || (c->flags&~0x500) || c->dma.count || c->dma.bytes ||
       (c->control&~0x0e) || p->fatal_taskfile)return AHCI_CONTROL_UNSUPPORTED;
    bool assertion=(c->control&4)!=0;
    if(!assertion && d->phase!=ATA_DEVICE_RESET_ASSERTED)return AHCI_CONTROL_UNSUPPORTED;
    if(!link_quiescent || p->pending || p->pio_active)return AHCI_CONTROL_BUSY;
    uint64_t clb=p->address64?p->command_list:(uint32_t)p->command_list;
    if((clb&1023) || clb>UINT64_MAX-1023 || p->slot>=32 ||
       !(p->ci&(UINT32_C(1)<<p->slot)) || c->header_address!=clb+p->slot*32)
        return AHCI_CONTROL_REJECTED;
    if(assertion && (p->generation==UINT64_MAX || d->generation==UINT64_MAX))
        return AHCI_CONTROL_REJECTED;
    /* Preflight the device transition before committing transport state. The
     * control state machine does no disk/DMA I/O; the backend remains borrowed. */
    struct ata_device device=*d;
    if(ata_device_control(&device,false,c->control)!=ATA_DEVICE_CONTROL_ACCEPTED)
        return AHCI_CONTROL_REJECTED;
    if(assertion) {
        if(!ahci_receive_invalidate(p,p->generation+1))return AHCI_CONTROL_REJECTED;
    }
    if(c->flags&0x100)p->update_signature=true; /* CFIS:SyncEscape after quiescence */
    p->tfd|=0x80; /* CFIS:Xmit: before the device receives the FIS */
    p->transferred=0; /* This control transfer carries no ATA data payload. */
    *d=device;
    if(c->flags&0x400) { /* CFIS:Success -> ClearCI after R_OK */
        p->tfd&=~UINT32_C(0x80);p->ci&=~(UINT32_C(1)<<p->slot);p->slot=32;
    }
    return AHCI_CONTROL_ACCEPTED;
}
