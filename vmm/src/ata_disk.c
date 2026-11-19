#include "ata_disk.h"
#include <stdlib.h>

static struct ata_disk_result fail(enum ata_disk_status status) {
    return (struct ata_disk_result){status,0};
}
struct ata_disk_result ata_disk_execute(const struct disk_backend *disk,
    const struct ata_disk_request *r,const struct ahci_prdt *plan) {
    if(!disk || !r)return fail(ATA_DISK_INVALID);
    if(r->command==0xe7 || r->command==0xea) {
        if(r->host_to_device)return fail(ATA_DISK_INVALID);
        return fail(disk_backend_flush(disk)?ATA_DISK_OK:ATA_DISK_IO);
    }
    if(r->command!=0x25 && r->command!=0x35)return fail(ATA_DISK_UNSUPPORTED);
    bool write_data=r->command==0x35;
    if(write_data!=r->host_to_device)return fail(ATA_DISK_INVALID);
    uint32_t sectors=r->sector_count?r->sector_count:65536;
    const uint64_t lba_limit=UINT64_C(1)<<48;
    uint64_t capacity=disk->size/512;
    if(r->lba>=lba_limit || sectors>lba_limit-r->lba ||
       r->lba>capacity || sectors>capacity-r->lba)return fail(ATA_DISK_RANGE);
    if(write_data&&!disk->writable)return fail(ATA_DISK_READ_ONLY);
    uint32_t bytes=sectors*512;
    if(!plan || !plan->entries || !plan->count || plan->bytes<bytes)return fail(ATA_DISK_INVALID);
    uint8_t *buffer=malloc(bytes);if(!buffer)return fail(ATA_DISK_NO_MEMORY);
    enum ata_disk_status status=ATA_DISK_OK;
    if(write_data) {
        if(!ahci_prdt_read(plan,0,buffer,bytes))status=ATA_DISK_INVALID;
        else if(!disk_backend_write(disk,r->lba*512,buffer,bytes) ||
                !disk_backend_flush(disk))status=ATA_DISK_IO;
    } else {
        if(!disk_backend_read(disk,r->lba*512,buffer,bytes))status=ATA_DISK_IO;
        else if(!ahci_prdt_write(plan,0,buffer,bytes))status=ATA_DISK_INVALID;
    }
    free(buffer);
    return (struct ata_disk_result){status,status==ATA_DISK_OK?bytes:0};
}
