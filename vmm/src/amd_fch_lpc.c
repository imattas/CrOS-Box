#include "amd_fch_lpc.h"
#include <string.h>
#define PORT80_DECODE UINT32_C(0x200000)
void amd_fch_lpc_init(struct amd_fch_lpc *d) {memset(d,0,sizeof *d);}
bool amd_fch_lpc_in(struct amd_fch_lpc *d,uint16_t port,unsigned width,uint32_t *value) {
    if(!value || width!=1 || port!=0xcd7 || d->pm_index!=0xec)return false;
    *value=d->lpc_enable;return true;
}
bool amd_fch_lpc_out(struct amd_fch_lpc *d,uint16_t port,unsigned width,uint32_t value) {
    if(width!=1 || value>255)return false;
    if(port==0xcd6){d->pm_index=(uint8_t)value;return true;}
    if(port==0xcd7 && d->pm_index==0xec) {
        /* Other bits need A20 input/AB routing behavior not yet represented. */
        if(value&~1u)return false;
        d->lpc_enable=(uint8_t)value;return true;
    }
    if(port==0x80 && d->lpc_enable && (d->decode&PORT80_DECODE) && d->port80)
        return d->port80(d->context,(uint8_t)value);
    return false;
}
bool amd_fch_lpc_mmio_read(struct amd_fch_lpc *d,uint32_t address,void *bytes,size_t size) {
    if(!bytes || size!=1 || address!=0xfed803ec)return false;
    *(uint8_t *)bytes=d->lpc_enable;return true;
}
bool amd_fch_lpc_mmio_write(struct amd_fch_lpc *d,uint32_t address,const void *bytes,size_t size) {
    if(!bytes || size!=1 || address!=0xfed803ec || (*(const uint8_t *)bytes&~1u))return false;
    d->lpc_enable=*(const uint8_t *)bytes;return true;
}
static bool valid(unsigned bus,unsigned dev,unsigned fn,unsigned offset,unsigned size) {
    return !bus && dev==0x14 && fn==3 && (size==1 || size==2 || size==4) &&
        !(offset&(size-1)) && offset<256 && size<=4-(offset&3);
}
static bool represented(unsigned offset) {
    /* These range registers describe disabled endpoints in this profile.
     * Nonzero configuration requires routing support before it can be accepted. */
    return offset==0x44 || offset==0x48 || offset==0x4c || offset==0x60 || offset==0x90;
}
bool amd_fch_lpc_config_read(void *ctx,unsigned bus,unsigned dev,unsigned fn,unsigned offset,unsigned size,uint32_t *value) {
    struct amd_fch_lpc *d=ctx;unsigned reg=offset&~3u;
    if(!value || !valid(bus,dev,fn,offset,size) || !represented(reg))return false;
    uint32_t word=reg==0x48?d->decode:0,mask=size==4?UINT32_MAX:(1u<<(size*8))-1;
    *value=(word>>((offset&3)*8))&mask;return true;
}
bool amd_fch_lpc_config_write(void *ctx,unsigned bus,unsigned dev,unsigned fn,unsigned offset,unsigned size,uint32_t value) {
    struct amd_fch_lpc *d=ctx;unsigned reg=offset&~3u;
    if(!valid(bus,dev,fn,offset,size) || !represented(reg))return false;
    uint32_t mask=size==4?UINT32_MAX:(1u<<(size*8))-1;
    if(value&~mask)return false;
    unsigned shift=(offset&3)*8;
    uint32_t candidate=((reg==0x48?d->decode:0)&~(mask<<shift))|(value<<shift);
    if(candidate&~(reg==0x48?PORT80_DECODE:0u))return false;
    if(reg==0x48)d->decode=candidate;
    return true;
}
bool amd_fch_lpc_resume_ready(const struct amd_fch_lpc *d) {return !d->lpc_enable && !d->decode;}
