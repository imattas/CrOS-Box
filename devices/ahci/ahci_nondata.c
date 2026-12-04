#include "ahci_nondata.h"
static bool overlap(uint64_t a,uint64_t an,uint64_t b,uint64_t bn){
    return a<b+bn && b<a+an; /* Validated guest ranges cannot overflow. */
}
enum ahci_dma_read_status ahci_nondata(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,const struct ahci_command *c,uint64_t pg,uint64_t dg){
    if(!p || !d || !m || !m->data || !c || !c->prepared)return AHCI_DMA_READ_REJECTED;
    if(pg!=p->generation || dg!=d->generation || !d->available || d->phase!=ATA_DEVICE_IDLE ||
       p->pending || p->pio_active || (p->tfd&0x88) || p->slot>=32 || !(p->ci&(1u<<p->slot)))
        return AHCI_DMA_READ_NOT_READY;
    bool set_mode=c->command==0xef;
    bool reset_policy=set_mode && (c->features==0x66 || c->features==0xcc);
    bool set_multiple=c->command==0xc6;
    bool flush=c->command==0xe7 || c->command==0xea;
    bool legacy_init=c->command==0x91;
    bool verify28=c->command==0x40;
    if(p->fatal_taskfile || p->update_signature ||
       c->kind!=AHCI_FIS_COMMAND || (!set_mode && !set_multiple && !flush && !legacy_init && !verify28 && c->command!=0x42) || c->flags ||
       (c->control&~0x0a) || (c->device&~((legacy_init || verify28)?0xef:0xe0)) || c->dma.count || c->dma.bytes)
        return AHCI_DMA_READ_UNSUPPORTED;
    /* nIEN is ignored for this SATA device, including polled commands. The
     * existing FIS interrupt state and AHCI interrupt masks remain independent. */
    if(set_mode ? ((!reset_policy && c->features!=3) ||
                  (reset_policy ? c->sector_count!=0 : c->sector_count>255) || c->lba!=0) :
       set_multiple ? (c->features || c->sector_count>255 || c->lba) :
       legacy_init ? (c->features || c->sector_count>255 || c->lba) :
       flush ? (c->command==0xea && (c->features || c->sector_count || c->lba)) :
       verify28 ? (c->features>255 || c->sector_count>255 || (c->lba>>24) || !(c->device&0x40)) :
       (c->features!=0 || !(c->device&0x40)))return AHCI_DMA_READ_UNSUPPORTED;
    /* ACS-3 7.32/table 76: 28-bit READ VERIFY, zero count means 256,
     * FEATURE is N/A, and no host data is transferred. Match the existing
     * legacy DMA/PIO taskfile mapping; nonzero expanded fields stay stops. */
    uint64_t lba=c->lba;if(verify28)lba|=(uint64_t)(c->device&15)<<24;
    uint64_t fb=p->address64?p->fis_base:(uint32_t)p->fis_base;
    uint64_t clb=p->address64?p->command_list:(uint32_t)p->command_list;
    if((fb&255) || (clb&1023) || !guest_ptr(m,fb,256) || !guest_ptr(m,clb,1024) ||
       c->header_address!=clb+p->slot*32 || (c->table_address&127) ||
       !guest_ptr(m,c->table_address,128) || overlap(fb,256,clb,1024) ||
       overlap(c->table_address,128,fb,256) || overlap(c->table_address,128,clb,1024))
        return AHCI_DMA_READ_REJECTED;
    /* ACS-3 7.33.4/table 211 and 7.32.4/7.45.4/table 202. Preflight reception on a
     * copy; publish only after the operation succeeds. N/A outputs are zero. */
    uint8_t fis[20]={0x34,0x40,0x40,0,0,0,0,0x40};
    if(set_mode || set_multiple || flush || legacy_init || verify28)fis[7]=0;
    struct ahci_receive next=*p;next.tfd|=0x80;next.transferred=0;
    struct ata_device device=*d;bool aborted=false;
    if(legacy_init){
        /* ACS-3 7.1.9: this virtual LBA disk does not implement obsolete CHS
         * initialization. Return an actual ABRT without changing its state. */
        aborted=true;fis[2]|=1;fis[3]=4;
    }else if(set_mode || set_multiple){
        enum ata_disk_status selected=set_multiple?ata_device_set_multiple(&device,dg,(uint8_t)c->sector_count):
            ata_device_set_features(&device,dg,(uint8_t)c->features,(uint8_t)c->sector_count);
        if(selected==ATA_DISK_UNSUPPORTED){
            /* ACS-3 7.45.5/table 219: unsupported transfer mode -> ABRT.
             * This is a received taskfile error, not an emulator failure. */
            aborted=true;fis[2]|=1;fis[3]=4;
        }else if(selected!=ATA_DISK_OK)return AHCI_DMA_READ_REJECTED;
    } else {
        struct ata_disk_request request={c->command,lba,c->sector_count,false};
        if(ata_device_execute(d,dg,&request,NULL).status!=ATA_DISK_OK)return AHCI_DMA_READ_BACKEND_ERROR;
    }
    if(ahci_receive_d2h(&next,pg,true,fis,sizeof fis)!=AHCI_RECEIVE_ACCEPTED)return AHCI_DMA_READ_REJECTED;
    if(ahci_receive_publish(&next,m,pg,true)!=AHCI_RECEIVE_PUBLISHED)return AHCI_DMA_READ_REJECTED;
    if((set_mode || set_multiple) && !aborted)*d=device;
    *p=next;return aborted?AHCI_DMA_READ_DEVICE_ERROR:AHCI_DMA_READ_COMPLETE;
}
