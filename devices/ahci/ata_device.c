#include "ata_device.h"
#include <string.h>

bool ata_device_init(struct ata_device *d,const struct disk_backend *disk){
    if(!d || !disk)return false;
    *d=(struct ata_device){.disk=*disk,.phase=ATA_DEVICE_UNINITIALIZED,
        .transfer={.iordy=true}};return true;
}
bool ata_device_set_serial(struct ata_device *d,const char *serial){
    if(!d || !serial || d->serial[0] || d->phase!=ATA_DEVICE_UNINITIALIZED || d->generation || d->available)return false;
    size_t n=0;while(n<21 && serial[n]){if((unsigned char)serial[n]<0x20 || (unsigned char)serial[n]>0x7e)return false;n++;}
    if(!n || n>20)return false;
    memcpy(d->serial,serial,n+1);return true;
}
static void id_word(uint8_t *p,unsigned index,uint16_t value){p[index*2]=(uint8_t)value;p[index*2+1]=(uint8_t)(value>>8);}
static void id_string(uint8_t *p,unsigned start,unsigned words,const char *s){
    size_t n=strlen(s);for(unsigned i=0;i<words*2;i++)p[start*2+(i^1)]=i<n?(uint8_t)s[i]:' ';
}
enum ata_disk_status ata_device_identify(const struct ata_device *d,uint64_t generation,uint8_t output[512]){
    if(!d || !output)return ATA_DISK_INVALID;
    if(d->generation!=generation || !d->available || d->phase!=ATA_DEVICE_IDLE)return ATA_DISK_NOT_READY;
    uint64_t capacity=d->disk.size/512;
    if(!d->serial[0] || !memchr(d->serial,0,sizeof d->serial) || !capacity || (d->disk.size&511) ||
       capacity>=(UINT64_C(1)<<48) || d->transfer.pio_mode>4 ||
       (d->transfer.dma_kind && d->transfer.dma_kind!=0x20 && d->transfer.dma_kind!=0x40) ||
       (d->transfer.dma_kind==0x20 && d->transfer.dma_mode>2) ||
       (d->transfer.dma_kind==0x40 && d->transfer.dma_mode>5) ||
       d->multiple_count>16 || (d->multiple_count && (d->multiple_count&(d->multiple_count-1))))return ATA_DISK_INVALID;
    uint8_t id[512]={0};id_word(id,0,0x40);id_word(id,2,0xc837);
    /* Obsolete compatibility geometry describes a bounded virtual translation,
     * not physical media. Current-CHS validity remains clear; CHS I/O is absent. */
    unsigned heads=capacity>=1008?16:1,sectors=capacity>=1008?63:1;
    uint64_t cylinders=capacity/(heads*sectors);if(cylinders>16383)cylinders=16383;
    id_word(id,1,(uint16_t)cylinders);id_word(id,3,(uint16_t)heads);id_word(id,6,(uint16_t)sectors);
    id_string(id,10,10,d->serial);id_string(id,23,4,"00000001");id_string(id,27,20,"CrOS-Box virtual SATA disk");
    id_word(id,47,0x8010);id_word(id,49,0xf00);id_word(id,50,0x4000);id_word(id,53,6);
    id_word(id,59,(uint16_t)(0x100|d->multiple_count));
    uint32_t legacy=(uint32_t)(capacity>0xfffffff?0xfffffff:capacity);
    id_word(id,60,(uint16_t)legacy);id_word(id,61,(uint16_t)(legacy>>16));
    id_word(id,63,(uint16_t)(7|(d->transfer.dma_kind==0x20?1u<<(8+d->transfer.dma_mode):0)));
    id_word(id,64,3);for(unsigned i=65;i<=68;i++)id_word(id,i,120);
    id_word(id,76,2); /* Gen1; no NCQ, DIPM or SSP. */
    /* Words80/81 stay unreported. No power/cache/security/SMART claim.
     * The implemented 48-bit command family and FUA/flush support are explicit. */
    id_word(id,83,0x7400);id_word(id,84,0x4040);id_word(id,86,0x3400);id_word(id,87,0x4040);
    id_word(id,88,(uint16_t)(0x3f|(d->transfer.dma_kind==0x40?1u<<(8+d->transfer.dma_mode):0)));
    for(unsigned i=0;i<4;i++)id_word(id,100+i,(uint16_t)(capacity>>(16*i)));
    id_word(id,106,0x4000); /* 512-byte logical/physical model sectors. */
    id[510]=0xa5;unsigned sum=0;for(unsigned i=0;i<511;i++)sum+=id[i];id[511]=(uint8_t)(0-sum);
    memcpy(output,id,512);return ATA_DISK_OK;
}
enum ata_device_control_result ata_device_control(struct ata_device *d,bool command,uint8_t control){
    if(!d)return ATA_DEVICE_CONTROL_REJECTED;
    if(d->phase==ATA_DEVICE_HARD_RESET_ASSERTED)return ATA_DEVICE_COMMAND_HELD;
    if(command)return d->phase==ATA_DEVICE_RESET_ASSERTED?ATA_DEVICE_COMMAND_HELD:ATA_DEVICE_NOT_CONTROL;
    if(control&~0x0e)return ATA_DEVICE_CONTROL_UNSUPPORTED;
    if(control&4){
        if(d->generation==UINT64_MAX)return ATA_DEVICE_CONTROL_REJECTED;
        ++d->generation;d->phase=ATA_DEVICE_RESET_ASSERTED;d->available=false;
        if(d->revert_defaults){d->transfer=(struct ata_transfer_state){.iordy=true};d->multiple_count=0;}
        memset(&d->reset_result,0,sizeof(d->reset_result));
    }else if(d->phase==ATA_DEVICE_RESET_ASSERTED){
        d->phase=ATA_DEVICE_DIAGNOSTICS;
    }
    d->control=control;return ATA_DEVICE_CONTROL_ACCEPTED;
}
bool ata_device_comreset(struct ata_device *d,uint64_t generation,bool asserted){
    if(!d || d->generation!=generation || (d->control&~0x0e))return false;
    if(!asserted){
        if(d->phase!=ATA_DEVICE_HARD_RESET_ASSERTED)return false;
        d->phase=ATA_DEVICE_DIAGNOSTICS;return true;
    }
    if(d->phase==ATA_DEVICE_HARD_RESET_ASSERTED)return true;
    if(d->generation==UINT64_MAX)return false;
    ++d->generation;d->available=false;d->phase=ATA_DEVICE_HARD_RESET_ASSERTED;
    /* SATA 3.0 11.1: hardware reset supersedes current command/reset state.
     * control retains the last received H2D byte, not the reset owner. Its
     * nIEN field does not gate this device-side sequence (10.3.5/Appendix C). */
    /* This device has not implemented SSP. ACS-3 4.21/7.45.17.7 distinguish
     * COMRESET default restoration from the separately selected SRST policy. */
    d->transfer=(struct ata_transfer_state){.iordy=true};d->revert_defaults=false;d->multiple_count=0;
    memset(&d->reset_result,0,sizeof d->reset_result);return true;
}
enum ata_disk_status ata_device_set_multiple(struct ata_device *d,uint64_t generation,uint8_t count){
    if(!d)return ATA_DISK_INVALID;
    if(d->generation!=generation || !d->available || d->phase!=ATA_DEVICE_IDLE)return ATA_DISK_NOT_READY;
    if(count>ATA_DEVICE_MULTIPLE_MAX || (count && (count&(count-1))))return ATA_DISK_UNSUPPORTED;
    d->multiple_count=count;return ATA_DISK_OK;
}
bool ata_device_run_diagnostics(struct ata_device *d,uint64_t generation){
    if(!d || d->phase!=ATA_DEVICE_DIAGNOSTICS || d->generation!=generation)return false;
    uint8_t buffer[512];
    bool passed=d->disk.size>=512 && !(d->disk.size%512) &&
        d->disk.size/512<=(UINT64_C(1)<<48) &&
        disk_backend_read(&d->disk,0,buffer,sizeof(buffer)) &&
        disk_backend_read(&d->disk,d->disk.size-512,buffer,sizeof(buffer));
    d->reset_result=(struct ata_device_reset_result){
        .generation=generation,.passed=passed,.status=passed?0x40:0,
        .error=passed?1:0,.count=1,.lba=1
    };
    d->phase=ATA_DEVICE_STATUS_PENDING;return true;
}
bool ata_device_peek_reset(const struct ata_device *d,struct ata_device_reset_result *out){
    if(!d || !out || d->phase!=ATA_DEVICE_STATUS_PENDING)return false;
    *out=d->reset_result;return true;
}
struct ata_device_reset_frame ata_device_reset_frame(const struct ata_device *d,uint64_t generation,bool interrupt_asserted){
    struct ata_device_reset_frame f={0};
    if(!d || d->phase!=ATA_DEVICE_STATUS_PENDING || d->generation!=generation ||
       d->reset_result.generation!=generation)return f;
    const struct ata_device_reset_result *r=&d->reset_result;
    f.valid=true;f.bytes[0]=0x34;f.bytes[1]=interrupt_asserted?0x40:0;f.bytes[2]=r->status;f.bytes[3]=r->error;
    f.bytes[4]=(uint8_t)r->lba;f.bytes[5]=(uint8_t)(r->lba>>8);
    f.bytes[6]=(uint8_t)(r->lba>>16);f.bytes[12]=r->count;
    return f;
}
bool ata_device_accept_reset(struct ata_device *d,uint64_t generation){
    if(!d || d->phase!=ATA_DEVICE_STATUS_PENDING || d->generation!=generation)return false;
    d->available=d->reset_result.passed;d->phase=ATA_DEVICE_IDLE;return true;
}
struct ata_disk_result ata_device_execute(struct ata_device *d,uint64_t generation,
    const struct ata_disk_request *r,const struct ahci_prdt *plan){
    if(!d)return (struct ata_disk_result){ATA_DISK_INVALID,0};
    if(d->phase!=ATA_DEVICE_IDLE || !d->available || d->generation!=generation)
        return (struct ata_disk_result){ATA_DISK_NOT_READY,0};
    return ata_disk_execute(&d->disk,r,plan);
}
static struct ata_disk_result pio_transfer(struct ata_device *d,uint64_t generation,
    uint64_t lba,uint16_t count,void *buffer,size_t bytes,bool write_data){
    if(!d || !buffer)return (struct ata_disk_result){ATA_DISK_INVALID,0};
    if(d->phase!=ATA_DEVICE_IDLE || !d->available || d->generation!=generation)
        return (struct ata_disk_result){ATA_DISK_NOT_READY,0};
    uint32_t sectors=count?count:65536;uint64_t limit=UINT64_C(1)<<48,capacity=d->disk.size/512;
    if(bytes!=(size_t)sectors*512)return (struct ata_disk_result){ATA_DISK_INVALID,0};
    if(lba>=limit || sectors>limit-lba || lba>capacity || sectors>capacity-lba)
        return (struct ata_disk_result){ATA_DISK_RANGE,0};
    if(write_data && !d->disk.writable)return (struct ata_disk_result){ATA_DISK_READ_ONLY,0};
    if(write_data ? (!disk_backend_write(&d->disk,lba*512,buffer,bytes) || !disk_backend_flush(&d->disk)) :
                   !disk_backend_read(&d->disk,lba*512,buffer,bytes))return (struct ata_disk_result){ATA_DISK_IO,0};
    return (struct ata_disk_result){ATA_DISK_OK,(uint32_t)bytes};
}
struct ata_disk_result ata_device_pio_read(struct ata_device *d,uint64_t generation,
    uint64_t lba,uint16_t count,void *buffer,size_t bytes){return pio_transfer(d,generation,lba,count,buffer,bytes,false);}
struct ata_disk_result ata_device_pio_write(struct ata_device *d,uint64_t generation,
    uint64_t lba,uint16_t count,const void *buffer,size_t bytes){return pio_transfer(d,generation,lba,count,(void *)buffer,bytes,true);}

enum ata_disk_status ata_device_set_features(struct ata_device *d,uint64_t generation,
    uint8_t feature,uint8_t count) {
    if(!d)return ATA_DISK_INVALID;
    if(d->phase!=ATA_DEVICE_IDLE || !d->available || d->generation!=generation)
        return ATA_DISK_NOT_READY;
    if(feature==0x66 || feature==0xcc) {
        d->revert_defaults=feature==0xcc;return ATA_DISK_OK;
    }
    if(feature!=3)return ATA_DISK_UNSUPPORTED;
    struct ata_transfer_state next=d->transfer;
    if(count<=1) { next.pio_mode=0;next.iordy=count==0; }
    else if(count>=8 && count<=12) { next.pio_mode=count-8;next.iordy=true; }
    else if(count>=0x20 && count<=0x22) { next.dma_kind=0x20;next.dma_mode=count-0x20; }
    else if(count>=0x40 && count<=0x45) { next.dma_kind=0x40;next.dma_mode=count-0x40; }
    else return ATA_DISK_UNSUPPORTED;
    next.last_request=count;d->transfer=next;return ATA_DISK_OK;
}
