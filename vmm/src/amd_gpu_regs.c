#include "amd_gpu_regs.h"
#include <string.h>

/* f1167629f209: NBIO segment0=0; INDEX/DATA=0/1, INDEX2/DATA2=0xe/0xf
 * in dwords. Both take byte addresses: atom_put_dst shifts an index-zero
 * write by two; amdgpu_device_indirect_rreg/wreg supplies bytes directly.
 */
#define INDEX2 0x38u
#define DATA2  0x3cu
#define INDEX  0u
#define DATA   4u

bool amd_gpu_regs_init(struct amd_gpu_regs *d,uint32_t aperture,void *context,
                      bool (*read)(void *,uint32_t,uint32_t *),
                      bool (*write)(void *,uint32_t,uint32_t)) {
    if(!d || aperture<0x40 || (aperture&3) || !read || !write)return false;
    memset(d,0,sizeof *d);d->aperture_bytes=aperture;d->context=context;
    d->read=read;d->write=write;return true;
}
void amd_gpu_regs_reset(struct amd_gpu_regs *d) {
    if(d){d->index=0;d->index_valid=false;d->mm_index=0;d->mm_index_valid=false;}
}
static bool access_ok(struct amd_gpu_regs *d,uint32_t offset,unsigned width) {
    return d && d->read && d->write && width==4 && !(offset&3) &&
           offset<d->aperture_bytes;
}
static bool target(struct amd_gpu_regs *d,uint32_t offset,uint32_t *address) {
    if(offset==DATA2 || offset==DATA) {
        if(offset==DATA) {
            if(!d->mm_index_valid)return false;
            *address=d->mm_index;
        } else {
            if(!d->index_valid)return false;
            *address=d->index;
        }
        /* Indirect self-access semantics are not established by this contract. */
        return *address!=INDEX && *address!=DATA && *address!=INDEX2 && *address!=DATA2;
    }
    *address=offset;return true;
}
bool amd_gpu_regs_read(struct amd_gpu_regs *d,uint32_t offset,unsigned width,uint32_t *out) {
    uint32_t address,value;
    if(!out || !access_ok(d,offset,width))return false;
    if(offset==INDEX) {
        if(!d->mm_index_valid)return false;
        *out=d->mm_index;return true;
    }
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
    if(offset==INDEX) {
        /* MM_APER bit31 selects VRAM, not register access. Only aligned
         * register-mode byte addresses are implemented here. */
        if(value&0x80000003u)return false;
        d->mm_index=value;d->mm_index_valid=true;return true;
    }
    if(offset==INDEX2) {
        /* Unaligned target behavior is intentionally unsupported. */
        if(value&3)return false;
        d->index=value;d->index_valid=true;return true;
    }
    if(!target(d,offset,&address))return false;
    return d->write(d->context,address,value);
}
