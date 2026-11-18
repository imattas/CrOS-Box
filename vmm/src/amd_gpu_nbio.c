#include "amd_gpu_nbio.h"
#include <string.h>

/* NBIO segment2 base 0xd20 dwords, offsets 0xf/0xc3/0xff, respectively.
 * gmc_v9_0.c consumes CONFIG_MEMSIZE in units of 1024*1024 bytes.
 */
#define STRAP0  0x34bcu
#define MEMSIZE 0x378cu
#define FB_EN   0x387cu
#define MIB    (1024u*1024u)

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
    default:return false;
    }
}
bool amd_gpu_nbio_write(void *context,uint32_t address,uint32_t value) {
    struct amd_gpu_nbio *d=context;
    if(!d || !d->memory || address!=FB_EN || (value&~3u))return false;
    d->fb_en=value;return true;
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
