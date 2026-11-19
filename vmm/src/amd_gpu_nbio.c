#include "amd_gpu_nbio.h"
#include <string.h>

/* NBIO segment2 base 0xd20 dwords, offsets 0xf/0xc3/0xff, respectively.
 * gmc_v9_0.c consumes CONFIG_MEMSIZE in units of 1024*1024 bytes.
 */
#define STRAP0  0x34bcu
#define MEMSIZE 0x378cu
#define FB_EN   0x387cu
#define MIB    (1024u*1024u)
#define DOORBELL_APER 0x3780u
#define SDMA0_RANGE   0x3bc0u
static bool valid_doorbell_range(uint32_t value) {
    /* Matching NBIO7 offsets are dword indices; SIZE counts dwords.
     * Ranges crossing the first doorbell page are not modeled. */
    return !(value&~0x001f0ffcu) &&
           (value&0xffcu)+((value>>16)&31u)*4u<=4096u;
}
bool amd_gpu_nbio_init_doorbells(struct amd_gpu_nbio *d,uint32_t aperture,uint32_t range) {
    if(!d || !d->memory || (aperture&~1u) || !valid_doorbell_range(range))return false;
    d->doorbell_aperture=aperture;d->sdma0_doorbell_range=range;
    d->doorbell_known=true;return true;
}
bool amd_gpu_nbio_routes_sdma0(const struct amd_gpu_nbio *d,uint64_t offset,size_t bytes) {
    if(!d || !d->memory || !d->doorbell_known || !d->doorbell_aperture ||
       (bytes!=4 && bytes!=8) || offset%bytes)return false;
    uint32_t base=d->sdma0_doorbell_range&0xffcu;
    uint32_t length=((d->sdma0_doorbell_range>>16)&31u)*4u;
    return offset>=base && offset-base<length && bytes<=length-(offset-base);
}

bool amd_gpu_nbio_init(struct amd_gpu_nbio *d,void *memory,size_t bytes,
                       uint32_t strap0,uint32_t fb_en) {
    if(!d || !memory || !bytes || bytes%MIB || bytes/MIB>UINT32_MAX ||
       (fb_en&~3u))return false;
    memset(d,0,sizeof *d);d->memory=memory;d->bytes=bytes;
    d->strap0=strap0;d->strap_known=true;d->fb_en=fb_en;return true;
}
bool amd_gpu_nbio_read(void *context,uint32_t address,uint32_t *value) {
    struct amd_gpu_nbio *d=context;
    if(!d || !d->memory || !value)return false;
    switch(address) {
    case STRAP0:if(!d->strap_known)return false;*value=d->strap0;return true;
    case MEMSIZE:*value=(uint32_t)(d->bytes/MIB);return true;
    case FB_EN:*value=d->fb_en;return true;
    case DOORBELL_APER:
        if(!d->doorbell_known)return false;
        *value=d->doorbell_aperture;return true;
    case SDMA0_RANGE:
        if(!d->doorbell_known)return false;
        *value=d->sdma0_doorbell_range;return true;
    default:return false;
    }
}
bool amd_gpu_nbio_write(void *context,uint32_t address,uint32_t value) {
    struct amd_gpu_nbio *d=context;
    if(!d || !d->memory)return false;
    if(address==FB_EN && !(value&~3u)) { d->fb_en=value;return true; }
    if(!d->doorbell_known)return false;
    if(address==DOORBELL_APER && !(value&~1u)) {
        d->doorbell_aperture=value;return true;
    }
    if(address==SDMA0_RANGE && valid_doorbell_range(value)) {
        d->sdma0_doorbell_range=value;return true;
    }
    return false;
}
static bool range(struct amd_gpu_nbio *d,uint64_t offset,size_t size,uint32_t gate) {
    return d && d->memory && (d->fb_en&gate) && size &&
           offset<d->bytes && size<=d->bytes-(size_t)offset;
}
bool amd_gpu_nbio_fb_read(struct amd_gpu_nbio *d,uint64_t offset,void *out,size_t size) {
    if(!out || !range(d,offset,size,1))return false;
    memmove(out,d->memory+(size_t)offset,size);return true;
}
bool amd_gpu_nbio_fb_write(struct amd_gpu_nbio *d,uint64_t offset,const void *in,size_t size) {
    if(!in || !range(d,offset,size,2))return false;
    memmove(d->memory+(size_t)offset,in,size);return true;
}
