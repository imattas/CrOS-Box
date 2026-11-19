#include "ata_device.h"
#include <string.h>

bool ata_device_init(struct ata_device *d,const struct disk_backend *disk){
    if(!d || !disk)return false;
    *d=(struct ata_device){.disk=*disk,.phase=ATA_DEVICE_UNINITIALIZED};return true;
}
enum ata_device_control_result ata_device_control(struct ata_device *d,bool command,uint8_t control){
    if(!d)return ATA_DEVICE_CONTROL_REJECTED;
    if(command)return d->phase==ATA_DEVICE_RESET_ASSERTED?ATA_DEVICE_COMMAND_HELD:ATA_DEVICE_NOT_CONTROL;
    if(control&~0x0e)return ATA_DEVICE_CONTROL_UNSUPPORTED;
    if(control&4){
        if(d->generation==UINT64_MAX)return ATA_DEVICE_CONTROL_REJECTED;
        ++d->generation;d->phase=ATA_DEVICE_RESET_ASSERTED;d->available=false;
        memset(&d->reset_result,0,sizeof(d->reset_result));
    }else if(d->phase==ATA_DEVICE_RESET_ASSERTED){
        d->phase=ATA_DEVICE_DIAGNOSTICS;
    }
    d->control=control;return ATA_DEVICE_CONTROL_ACCEPTED;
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
