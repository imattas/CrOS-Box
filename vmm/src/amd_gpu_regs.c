#include "amd_gpu_regs.h"
#include <string.h>

/* f1167629f209: NBIO instance0 segment0=0; INDEX2=0xe, DATA2=0xf
 * in dwords. amdgpu_device_indirect_rreg/wreg writes a byte address.
 */
#define INDEX2 0x38u
#define DATA2  0x3cu

bool amd_gpu_regs_init(struct amd_gpu_regs *d,uint32_t aperture,void *context,
                      bool (*read)(void *,uint32_t,uint32_t *),
                      bool (*write)(void *,uint32_t,uint32_t)) {
    if(!d || aperture<0x40 || (aperture&3) || !read || !write)return false;
    memset(d,0,sizeof *d);d->aperture_bytes=aperture;d->context=context;
    d->read=read;d->write=write;return true;
}
void amd_gpu_regs_reset(struct amd_gpu_regs *d) {
    if(d){d->index=0;d->index_valid=false;}
}
static bool access_ok(struct amd_gpu_regs *d,uint32_t offset,unsigned width) {
    return d && d->read && d->write && width==4 && !(offset&3) &&
           offset<d->aperture_bytes;
}
static bool target(struct amd_gpu_regs *d,uint32_t offset,uint32_t *address) {
    if(offset==DATA2) {
        if(!d->index_valid)return false;
        *address=d->index;
        /* Indirect self-access semantics are not established by this contract. */
        return *address!=INDEX2 && *address!=DATA2;
    }
    *address=offset;return true;
}
bool amd_gpu_regs_read(struct amd_gpu_regs *d,uint32_t offset,unsigned width,uint32_t *out) {
    uint32_t address,value;
    if(!out || !access_ok(d,offset,width))return false;
    if(offset==INDEX2) {
        if(!d->index_valid)return false;
        *out=d->index;return true;
    }
    if(!target(d,offset,&address) || !d->read(d->context,address,&value))return false;
    *out=value;return true;
}
bool amd_gpu_regs_write(struct amd_gpu_regs *d,uint32_t offset,unsigned width,uint32_t value) {
    uint32_t address;
    if(!access_ok(d,offset,width))return false;
    if(offset==INDEX2) {
        /* Unaligned target behavior is intentionally unsupported. */
        if(value&3)return false;
        d->index=value;d->index_valid=true;return true;
    }
    if(!target(d,offset,&address))return false;
    return d->write(d->context,address,value);
}
