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
    if(p->fatal_taskfile || p->update_signature || (d->control&2) ||
       c->kind!=AHCI_FIS_COMMAND || c->command!=0x42 || c->flags || c->features ||
       (c->control&~8) || (c->device&~0xe0) || !(c->device&0x40) || c->dma.count || c->dma.bytes)
        return AHCI_DMA_READ_UNSUPPORTED;
    uint64_t fb=p->address64?p->fis_base:(uint32_t)p->fis_base;
    uint64_t clb=p->address64?p->command_list:(uint32_t)p->command_list;
    if((fb&255) || (clb&1023) || !guest_ptr(m,fb,256) || !guest_ptr(m,clb,1024) ||
       c->header_address!=clb+p->slot*32 || (c->table_address&127) ||
       !guest_ptr(m,c->table_address,128) || overlap(fb,256,clb,1024) ||
       overlap(c->table_address,128,fb,256) || overlap(c->table_address,128,clb,1024))
        return AHCI_DMA_READ_REJECTED;
    /* ACS-3 7.33.4/table 211: same extended normal outputs as READ DMA EXT.
     * Preflight reception on a copy; no success is published before real I/O. */
    uint8_t fis[20]={0x34,0x40,0x40,0,0,0,0,0x40};
    struct ahci_receive next=*p;next.tfd|=0x80;next.transferred=0;
    if(ahci_receive_d2h(&next,pg,true,fis,sizeof fis)!=AHCI_RECEIVE_ACCEPTED)return AHCI_DMA_READ_REJECTED;
    struct ata_disk_request request={0x42,c->lba,c->sector_count,false};
    if(ata_device_execute(d,dg,&request,NULL).status!=ATA_DISK_OK)return AHCI_DMA_READ_BACKEND_ERROR;
    if(ahci_receive_publish(&next,m,pg,true)!=AHCI_RECEIVE_PUBLISHED)return AHCI_DMA_READ_REJECTED;
    *p=next;return AHCI_DMA_READ_COMPLETE;
}
