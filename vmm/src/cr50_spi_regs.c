#include "cr50_spi_regs.h"
#include <string.h>

void cr50_spi_regs_init(struct cr50_spi_regs *r,struct cr50 *device) {
    memset(r,0,sizeof *r);r->device=device;
}
bool cr50_spi_regs_set_version(struct cr50_spi_regs *r,const uint8_t *value,size_t size) {
    if(!r || !r->device || r->device->fault || r->version_valid || !value ||
       size<2 || size>sizeof r->version || value[size-1] || memchr(value,0,size-1))
        return false;
    memmove(r->version,value,size);r->version_cursor=0;r->version_valid=true;
    return true;
}
bool cr50_spi_regs_read(void *context,uint32_t address,uint8_t *out,size_t size) {
    struct cr50_spi_regs *r=context;
    if(!r || !r->device || r->device->fault || !out || !size || size>64)return false;
    if(address==8) {
        /* Original production firmware leaves this read's TX bytes untouched.
         * Only the traced four-byte operation is supported. Initial bytes are
         * deliberately unknown, not fabricated zero-valued register state. */
        if(size!=4 || (r->known&15)!=15)return false;
        memcpy(out,r->snapshot,4);return true;
    }
    uint8_t data[64];bool ok=false;
    switch(address) {
    case 0xf90:
        if(!r->version_valid || r->version_cursor>=sizeof r->version)return false;
        for(size_t i=0;i<size;i++) {
            data[i]=r->version[r->version_cursor];
            if(data[i])r->version_cursor++;
        }
        ok=true;break;
    case 0: if(size==1)ok=cr50_read(r->device,0,data,1);break;
    /* Original production routine 0x6dd90 and public IF_CAPABILITY_REG /
     * CR50_RID agree; verified by original-instruction SPI FIFO publication. */
    case 0x14:
        if(size==4){memcpy(data,"\x15\x06\0\x30",4);ok=true;}break;
    case 0xf04: if(size==1){data[0]=0;ok=true;}break;
    case 0x18:
        if(size==1 || size==4)ok=cr50_read(r->device,1,data,4);
        break;
    case 0x24: ok=cr50_read(r->device,5,data,size);break;
    case 0xf00: if(size==4)ok=cr50_read(r->device,6,data,4);break;
    default:return false;
    }
    if(!ok)return false;
    memcpy(r->snapshot,data,size);
    r->known|=size==64?UINT64_MAX:(UINT64_C(1)<<size)-1;
    memcpy(out,data,size);return true;
}
bool cr50_spi_regs_write(void *context,uint32_t address,const uint8_t *data,size_t size) {
    struct cr50_spi_regs *r=context;
    if(!r || !r->device || r->device->fault || !data || !size)return false;
    /* Verified original register-write path has no non-stack stores; writes
     * do not replace the separate read snapshot or acknowledge TPM work. */
    if(address==8)return size==4;
    if(address==0xf90) {
        if(!r->version_valid || size!=1)return false;
        r->version_cursor=0;return true;
    }
    uint8_t selector;
    uint8_t status[4]={0};
    switch(address) {
    case 0: if(size!=1)return false;selector=0;break;
    case 0x18:
        if(size!=1 && size!=4)return false;
        memcpy(status,data,size);data=status;size=4;selector=1;break;
    case 0x24: if(size>64)return false;selector=5;break;
    default:return false;
    }
    /* The existing engine mutates a staging buffer before rejecting malformed
     * FIFO input. Stage the register object so a rejected access is atomic.
     * Engine failure, unlike unsupported input, retains its explicit fault. */
    struct cr50 staged=*r->device;
    bool ok=cr50_write(&staged,selector,data,size);
    if(ok || staged.fault)*r->device=staged;
    return ok;
}
