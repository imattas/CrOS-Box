#include "ahci_dma_read.h"
static bool overlap(uint64_t a,uint64_t an,uint64_t b,uint64_t bn){
    return a<b+bn && b<a+an; /* All ranges have passed guest_ptr bounds checks. */
}
static enum ahci_dma_read_status transfer(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg,bool write_data){
    if(!p || !d || !m || !m->data)return AHCI_DMA_READ_REJECTED;
    if(pg!=p->generation || dg!=d->generation || !d->available || d->phase!=ATA_DEVICE_IDLE)
        return AHCI_DMA_READ_NOT_READY;
    if(p->pending || p->pio_active || (p->tfd&0x88) || p->slot>=32 || !(p->ci&(1u<<p->slot)))
        return AHCI_DMA_READ_NOT_READY;
    if(p->fatal_taskfile || p->update_signature || (d->control&2))return AHCI_DMA_READ_UNSUPPORTED;
    struct ahci_command c={0};
    enum ahci_command_status prepared=ahci_command_prepare(&c,m,p->command_list,p->slot,p->address64);
    if(prepared!=AHCI_COMMAND_OK)return prepared==AHCI_COMMAND_UNSUPPORTED?
        AHCI_DMA_READ_UNSUPPORTED:AHCI_DMA_READ_REJECTED;
    enum ahci_dma_read_status result=AHCI_DMA_READ_UNSUPPORTED;
    if(c.kind!=AHCI_FIS_COMMAND || c.command!=(write_data?0x35:0x25) ||
       c.flags!=(write_data?0x40:0) || c.features ||
       (c.control&~8) || (c.device&~0xe0) || !(c.device&0x40))goto done;
    uint64_t fb=p->address64?p->fis_base:(uint32_t)p->fis_base;
    uint64_t clb=p->address64?p->command_list:(uint32_t)p->command_list;
    result=AHCI_DMA_READ_REJECTED;
    if((fb&255) || !guest_ptr(m,fb,256) || overlap(fb,256,clb,1024))goto done;
    uint64_t table_size=128+(uint64_t)c.dma.count*16;
    if(!guest_ptr(m,c.table_address,table_size))goto done;
    if(overlap(c.table_address,table_size,clb,1024) || overlap(c.table_address,table_size,fb,256))goto done;
    uint32_t bytes=(c.sector_count?c.sector_count:65536u)*512u;
    if(c.dma.bytes<bytes)goto done;
    uint64_t total=0;bool ioc=false;
    for(unsigned i=0;i<c.dma.count;i++){
        const struct ahci_prd *prd=&c.dma.entries[i];
        if(overlap(prd->address,prd->length,fb,256) || overlap(prd->address,prd->length,clb,1024) ||
           overlap(prd->address,prd->length,c.table_address,table_size))goto done;
        total+=prd->length;
        if(prd->interrupt && total<=bytes)ioc=true;
    }
    /* ACS-3 7.22.4/7.59.4/table 211: zero reserved normal-output fields. This virtual
     * disk returns DRDY after actual successful I/O; no error FIS is fabricated.
     * SATA 3.0 10.3.5: the D2H I bit is not suppressed by nIEN. */
    uint8_t fis[20]={0x34,0x40,0x40,0};
    fis[7]=0x40;
    struct ahci_receive next=*p;next.tfd|=0x80;next.transferred=0;
    if(ahci_receive_d2h(&next,pg,true,fis,sizeof fis)!=AHCI_RECEIVE_ACCEPTED)goto done;
    struct ata_disk_request request={.command=c.command,.lba=c.lba,.sector_count=c.sector_count,
        .host_to_device=write_data};
    struct ata_disk_result transfer=ata_device_execute(d,dg,&request,&c.dma);
    if(transfer.status!=ATA_DISK_OK){result=AHCI_DMA_READ_BACKEND_ERROR;goto done;}
    next.transferred=transfer.bytes_completed;
    if(ioc)next.interrupt_status|=0x20;
    /* Preflight established stable, disjoint completion destinations. */
    if(ahci_receive_publish(&next,m,pg,true)!=AHCI_RECEIVE_PUBLISHED)goto done;
    *p=next;result=AHCI_DMA_READ_COMPLETE;
done:
    ahci_command_release(&c);return result;
}
enum ahci_dma_read_status ahci_dma_read(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg){return transfer(p,d,m,pg,dg,false);}
enum ahci_dma_read_status ahci_dma_write(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg){return transfer(p,d,m,pg,dg,true);}
