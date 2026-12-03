#include "ahci_dma_read.h"
#include "ahci_pio.h"
#include <stdlib.h>
static bool overlap(uint64_t a,uint64_t an,uint64_t b,uint64_t bn){
    return a<b+bn && b<a+an; /* All ranges have passed guest_ptr bounds checks. */
}
static enum ahci_dma_read_status range_error(struct ahci_receive *p,
    struct guest_memory *m,uint64_t generation){
    /* ACS-3 IDNF: a well-formed LBA request outside this device's addressable
     * range is a device error. Keep other host/backend failures explicit. */
    uint8_t fis[20]={0x34,0x40,0x41,0x10}; /* D2H, I, DRDY|ERR, IDNF. */
    struct ahci_receive next=*p;next.tfd|=0x80;next.transferred=0;
    if(ahci_receive_d2h(&next,generation,true,fis,sizeof fis)!=AHCI_RECEIVE_ACCEPTED ||
       ahci_receive_publish(&next,m,generation,true)!=AHCI_RECEIVE_PUBLISHED)
        return AHCI_DMA_READ_REJECTED;
    *p=next;return AHCI_DMA_READ_DEVICE_ERROR;
}
static enum ahci_dma_read_status transfer(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg,uint8_t opcode){
    bool identify=opcode==0xec;
    bool pio28=opcode==0x20 || opcode==0x30 || opcode==0xc4 || opcode==0xc5;
    bool legacy=opcode==0xc8 || opcode==0xca || pio28;
    bool multiple=opcode==0x29 || opcode==0x39 || opcode==0xce || opcode==0xc4 || opcode==0xc5;
    bool write_data=opcode==0x35 || opcode==0x34 || opcode==0xca || opcode==0x3d ||
        opcode==0x39 || opcode==0xce || opcode==0x30 || opcode==0xc5;
    if(!p || !d || !m || !m->data)return AHCI_DMA_READ_REJECTED;
    if(pg!=p->generation || dg!=d->generation || !d->available || d->phase!=ATA_DEVICE_IDLE)
        return AHCI_DMA_READ_NOT_READY;
    if(p->pending || p->pio_active || (p->tfd&0x88) || p->slot>=32 || !(p->ci&(1u<<p->slot)))
        return AHCI_DMA_READ_NOT_READY;
    if(p->fatal_taskfile || p->update_signature)return AHCI_DMA_READ_UNSUPPORTED;
    struct ahci_command c={0};
    enum ahci_command_status prepared=ahci_command_prepare(&c,m,p->command_list,p->slot,p->address64);
    if(prepared!=AHCI_COMMAND_OK)return prepared==AHCI_COMMAND_UNSUPPORTED?
        AHCI_DMA_READ_UNSUPPORTED:AHCI_DMA_READ_REJECTED;
    enum ahci_dma_read_status result=AHCI_DMA_READ_UNSUPPORTED;
    if(c.kind!=AHCI_FIS_COMMAND || c.command!=opcode ||
       c.flags!=(write_data?0x40:0) || (!identify && c.features) ||
       (c.control&~0x0a) || (c.device&~(legacy?0xef:0xe0)) || (!identify && !(c.device&0x40)))goto done;
    if(legacy){
        /* Upper taskfile bytes are not part of a 28-bit request. This subset
         * rejects nonzero upper fields rather than silently truncating them. */
        if(c.lba>>24 || c.sector_count>255)goto done;
        c.lba|=(uint64_t)(c.device&15)<<24;
        if(pio28 && (uint64_t)(c.sector_count?c.sector_count:256)>(UINT64_C(1)<<28)-c.lba){
            result=AHCI_DMA_READ_BACKEND_ERROR;goto done;
        }
    }
    /* SATA 3.0 10.3.4/10.3.5 and Appendix C: nIEN is ignored in received
     * H2D FISes; it does not suppress the device's pending interrupt state. */
    uint64_t fb=p->address64?p->fis_base:(uint32_t)p->fis_base;
    uint64_t clb=p->address64?p->command_list:(uint32_t)p->command_list;
    result=AHCI_DMA_READ_REJECTED;
    if((fb&255) || !guest_ptr(m,fb,256) || overlap(fb,256,clb,1024))goto done;
    uint64_t table_size=128+(uint64_t)c.dma.count*16;
    if(!guest_ptr(m,c.table_address,table_size))goto done;
    if(overlap(c.table_address,table_size,clb,1024) || overlap(c.table_address,table_size,fb,256))goto done;
    uint32_t bytes=identify?512:(c.sector_count?c.sector_count:(legacy?256u:65536u))*512u;
    if(c.dma.bytes<bytes)goto done;
    uint64_t total=0;bool ioc=false;
    for(unsigned i=0;i<c.dma.count;i++){
        const struct ahci_prd *prd=&c.dma.entries[i];
        if(overlap(prd->address,prd->length,fb,256) || overlap(prd->address,prd->length,clb,1024) ||
           overlap(prd->address,prd->length,c.table_address,table_size))goto done;
        total+=prd->length;
        if(prd->interrupt && total<=bytes)ioc=true;
    }
    if(multiple && !d->multiple_count){
        struct ahci_receive next=*p;next.tfd|=0x80;next.transferred=0;
        uint8_t aborted[20]={0x34,0x40,0x41,4,0,0,0,0x40};
        if(ahci_receive_d2h(&next,pg,true,aborted,20)!=AHCI_RECEIVE_ACCEPTED ||
           ahci_receive_publish(&next,m,pg,true)!=AHCI_RECEIVE_PUBLISHED)goto done;
        *p=next;result=AHCI_DMA_READ_DEVICE_ERROR;goto done;
    }
    if(multiple && (d->multiple_count>ATA_DEVICE_MULTIPLE_MAX ||
       (d->multiple_count&(d->multiple_count-1)))){result=AHCI_DMA_READ_UNSUPPORTED;goto done;}
    if(opcode==0x24 || opcode==0x34 || multiple || pio28 || identify){
        /* The device PIO helper has EXT count semantics. Normalize legacy
         * zero to 256 rather than accidentally requesting 65,536 sectors. */
        uint16_t pio_count=pio28 && !c.sector_count?256:c.sector_count;
        uint64_t sectors=pio_count?pio_count:65536,capacity=d->disk.size/512;
        if(!identify && (c.lba>= (UINT64_C(1)<<48) || sectors>(UINT64_C(1)<<48)-c.lba ||
           c.lba>capacity || sectors>capacity-c.lba)){
            result=range_error(p,m,pg);goto done;
        }
        uint8_t *data=malloc(bytes);if(!data)goto done;
        if(!write_data){
            struct ata_disk_result read=identify?
                (struct ata_disk_result){ata_device_identify(d,dg,data),512}:
                ata_device_pio_read(d,dg,c.lba,pio_count,data,bytes);
            if(read.status!=ATA_DISK_OK){free(data);result=AHCI_DMA_READ_BACKEND_ERROR;goto done;}
        }
        struct ahci_receive next=*p;next.tfd|=0x80;next.transferred=0;
        struct ahci_pio_stream stream={0};
        if(!ahci_pio_stream_init(&stream,&next,m,pg,&c.dma)){free(data);goto done;}
        /* SATA 3.0 11.7/11.8: sectors or negotiated MULTIPLE DRQ blocks.
         * Reads complete through
         * final E_Status; writes retain BSY through every block and use a final
         * D2H after backend commit. All metadata/data ranges were checked. */
        uint8_t setup[20]={0x5f,0x60,0x48,0,0,0,0,0x40,0,0,0,0,0,0,0,0,0,2};
        uint32_t block=multiple?(uint32_t)d->multiple_count*512:512;
        for(uint32_t offset=0;offset<bytes;){
            uint32_t chunk=bytes-offset;if(chunk>block)chunk=block;
            setup[1]=write_data?(offset?0x40:0):0x60;
            setup[15]=!write_data && offset+chunk==bytes?0x40:0xc0;
            setup[16]=(uint8_t)chunk;setup[17]=(uint8_t)(chunk>>8);
            if(ahci_pio_setup(&next,m,pg,true,setup,20)!=AHCI_RECEIVE_PUBLISHED ||
               (write_data?ahci_pio_stream_read(&stream,data+offset,chunk):
                           ahci_pio_stream_data(&stream,data+offset,chunk))!=AHCI_RECEIVE_PUBLISHED){
                free(data);goto done;
            }
            offset+=chunk;
        }
        if(write_data){
            struct ata_disk_result written=ata_device_pio_write(d,dg,c.lba,pio_count,data,bytes);
            if(written.status!=ATA_DISK_OK){
                free(data);*p=next;result=AHCI_DMA_READ_BACKEND_PROGRESS_ERROR;goto done;
            }
            uint8_t status[20]={0x34,0x40,0x40,0,0,0,0,0x40};
            if(ahci_receive_d2h(&next,pg,true,status,20)!=AHCI_RECEIVE_ACCEPTED ||
               ahci_receive_publish(&next,m,pg,true)!=AHCI_RECEIVE_PUBLISHED){free(data);goto done;}
        }
        free(data);*p=next;result=AHCI_DMA_READ_COMPLETE;goto done;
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
    if(transfer.status==ATA_DISK_RANGE){result=range_error(p,m,pg);goto done;}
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
    struct guest_memory *m,uint64_t pg,uint64_t dg){return transfer(p,d,m,pg,dg,0x25);}
enum ahci_dma_read_status ahci_dma_write(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg){return transfer(p,d,m,pg,dg,0x35);}
enum ahci_dma_read_status ahci_dma_write_fua(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg){return transfer(p,d,m,pg,dg,0x3d);}

enum ahci_dma_read_status ahci_dma_read28(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg){return transfer(p,d,m,pg,dg,0xc8);}
enum ahci_dma_read_status ahci_dma_write28(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg){return transfer(p,d,m,pg,dg,0xca);}
enum ahci_dma_read_status ahci_pio_read(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg){return transfer(p,d,m,pg,dg,0x24);}
enum ahci_dma_read_status ahci_pio_write(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg){return transfer(p,d,m,pg,dg,0x34);}
enum ahci_dma_read_status ahci_pio_multiple(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg,uint8_t opcode){
    if(opcode!=0x29 && opcode!=0x39 && opcode!=0xce)return AHCI_DMA_READ_UNSUPPORTED;
    return transfer(p,d,m,pg,dg,opcode);
}
enum ahci_dma_read_status ahci_pio_legacy(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg,uint8_t opcode){
    if(opcode!=0x20 && opcode!=0x30 && opcode!=0xc4 && opcode!=0xc5)return AHCI_DMA_READ_UNSUPPORTED;
    return transfer(p,d,m,pg,dg,opcode);
}
enum ahci_dma_read_status ahci_identify(struct ahci_receive *p,struct ata_device *d,
    struct guest_memory *m,uint64_t pg,uint64_t dg){return transfer(p,d,m,pg,dg,0xec);}
