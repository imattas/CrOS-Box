#include "ahci_receive.h"
#include <string.h>

static uint32_t signature(const uint8_t *f) {
    return ((uint32_t)f[6]<<24)|((uint32_t)f[5]<<16)|((uint32_t)f[4]<<8)|f[12];
}
enum ahci_receive_result ahci_receive_d2h(struct ahci_receive *p,uint64_t generation,
                                         bool running,const uint8_t *f,size_t length) {
    if(!p || !f || length!=20 || generation!=p->generation)return AHCI_RECEIVE_REJECTED;
    if(p->pending || p->pio_active)return AHCI_RECEIVE_BUSY;
    if(p->fatal_taskfile)return AHCI_RECEIVE_UNSUPPORTED;
    if(f[0]!=0x34 || (f[1]&~0x40) || f[11] || f[14] || f[15] ||
       f[16] || f[17] || f[18] || f[19])return AHCI_RECEIVE_UNSUPPORTED;
    /* AHCI 1.3.1 NDR:Accept: ownership check precedes stopped-port handling. */
    if(!(p->tfd&0x88))return AHCI_RECEIVE_IGNORED;
    /* Unsolicited running reception is outside this active-command subset. */
    if(running && (p->slot>=32 || !(p->ci&(UINT32_C(1)<<p->slot))))
        return AHCI_RECEIVE_UNSUPPORTED;
    memcpy(p->fis,f,20);p->pending=true;p->running=running;
    if(!running) { /* P:RegFisUpdate, even when FRE is still clear. */
        p->signature=signature(f);p->update_signature=false;
    }
    return AHCI_RECEIVE_ACCEPTED;
}
enum ahci_receive_result ahci_receive_publish(struct ahci_receive *p,struct guest_memory *m,
                                             uint64_t generation,bool receive_enabled) {
    if(!p || !p->pending || generation!=p->generation)return AHCI_RECEIVE_REJECTED;
    if(!receive_enabled)return p->running?AHCI_RECEIVE_UNSUPPORTED:AHCI_RECEIVE_DEFERRED;
    if(!m || !m->data)return AHCI_RECEIVE_DMA_FAULT;
    uint64_t fb=p->address64?p->fis_base:(uint32_t)p->fis_base;
    uint64_t clb=p->address64?p->command_list:(uint32_t)p->command_list;
    uint8_t *receive=(fb&255)?NULL:guest_ptr(m,fb,256);
    if(!receive)return AHCI_RECEIVE_DMA_FAULT;
    uint8_t status=p->fis[2];
    bool complete=p->running && !(status&0x89); /* neither ERR, BSY nor DRQ */
    uint8_t *prdbc=NULL;
    if(complete) {
        if(p->slot>=32 || !(p->ci&(UINT32_C(1)<<p->slot)))return AHCI_RECEIVE_REJECTED;
        uint8_t *headers=(clb&1023)?NULL:guest_ptr(m,clb,1024);
        if(!headers)return AHCI_RECEIVE_DMA_FAULT;
        /* No defined completion ordering for aliased software-owned buffers. */
        if(fb<clb+1024 && clb<fb+256)return AHCI_RECEIVE_UNSUPPORTED;
        prdbc=headers+p->slot*32+4;
    }
    /* All required DMA destinations have been validated before publication. */
    memcpy(receive+0x40,p->fis,20);
    p->tfd=((uint32_t)p->fis[3]<<8)|status;
    if(p->running) {
        if(status&1) {
            p->interrupt_status|=UINT32_C(1)<<30;p->fatal_taskfile=true;
        } else {
            if(complete) {
                for(unsigned i=0;i<4;i++)prdbc[i]=(uint8_t)(p->transferred>>(i*8));
                p->ci&=~(UINT32_C(1)<<p->slot);p->slot=32;
                if(p->fis[1]&0x40)p->interrupt_status|=1;
            }
            if(p->update_signature) {
                p->signature=signature(p->fis);p->update_signature=false;
            }
        }
    }
    p->pending=false;memset(p->fis,0,sizeof(p->fis));
    return AHCI_RECEIVE_PUBLISHED;
}
bool ahci_receive_invalidate(struct ahci_receive *p,uint64_t generation) {
    if(!p || generation<=p->generation)return false;
    p->pending=false;p->running=false;memset(p->fis,0,sizeof(p->fis));
    p->pio_active=false;p->pio_interrupt=false;p->pio_input=false;p->pio_count=0;
    p->pio_status=p->pio_error=0;
    p->generation=generation;return true;
}
