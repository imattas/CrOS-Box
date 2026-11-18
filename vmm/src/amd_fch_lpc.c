#include "amd_fch_lpc.h"
#include <string.h>
#define PORT80_DECODE UINT32_C(0x200000)
void amd_fch_lpc_init(struct amd_fch_lpc *d) {
    memset(d,0,sizeof *d);
    /* Explicit 16MiB board range, decode disabled. Not a reset-value claim. */
    d->rom_range2=UINT32_C(0xffffff00);
    d->acpi_mmio_decode=2; /* Existing post-DRAM diagnostic MMIO entry. */
}
static bool pm04_span(unsigned index,unsigned size) {
    return index>=4 && index<8 && (size==1 || size==2 || size==4) && !(index&(size-1)) && size<=8-index;
}
static bool pm_read(const struct amd_fch_lpc *d,unsigned index,unsigned size,uint32_t *value) {
    if(!value)return false;
    if(index<4 && pm04_span(index+4,size) && d->configure_pm_decode) {
        uint32_t mask=size==4?UINT32_MAX:(1u<<(size*8))-1;
        *value=(d->pm_decode>>(index*8))&mask;return true;
    }
    if(pm04_span(index,size)) {
        uint32_t mask=size==4?UINT32_MAX:(1u<<(size*8))-1;
        *value=(d->acpi_mmio_decode>>((index-4)*8))&mask;return true;
    }
    if(index!=0xec || size!=1)return false;
    *value=d->lpc_enable;return true;
}
static bool pm_write(struct amd_fch_lpc *d,unsigned index,unsigned size,uint32_t value) {
    if(index<4 && pm04_span(index+4,size) && d->configure_pm_decode) {
        unsigned shift=index*8;uint32_t mask=size==4?UINT32_MAX:(1u<<(size*8))-1;
        if(value&~mask)return false;
        uint32_t next=(d->pm_decode&~(mask<<shift))|(value<<shift);
        if(!d->configure_pm_decode(d->pm_context,next))return false;
        d->pm_decode=next;return true;
    }
    if(pm04_span(index,size)) {
        unsigned shift=(index-4)*8;uint32_t mask=size==4?UINT32_MAX:(1u<<(size*8))-1;
        if(value&~mask)return false;
        uint32_t next=(d->acpi_mmio_decode&~(mask<<shift))|(value<<shift);
        if(next&~2u)return false; /* BIOSRAM and remaining bits unimplemented. */
        d->acpi_mmio_decode=next;return true;
    }
    if(index!=0xec || size!=1 || (value&~1u))return false;
    d->lpc_enable=(uint8_t)value;return true;
}
bool amd_fch_lpc_in(struct amd_fch_lpc *d,uint16_t port,unsigned width,uint32_t *value) {
    return width==1 && port==0xcd7 && pm_read(d,d->pm_index,1,value);
}
bool amd_fch_lpc_out(struct amd_fch_lpc *d,uint16_t port,unsigned width,uint32_t value) {
    if(width!=1 || value>255)return false;
    if(port==0xcd6){d->pm_index=(uint8_t)value;return true;}
    if(port==0xcd7)return pm_write(d,d->pm_index,1,value);
    if(port==0x80 && d->lpc_enable && (d->decode&PORT80_DECODE) && d->port80)
        return d->port80(d->context,(uint8_t)value);
    return false;
}
bool amd_fch_lpc_mmio_read(struct amd_fch_lpc *d,uint32_t address,void *bytes,size_t size) {
    uint32_t value;
    if(!bytes || size>4 || !(d->acpi_mmio_decode&2) || address<0xfed80300 || address>=0xfed80400 ||
       !pm_read(d,address-0xfed80300,(unsigned)size,&value))return false;
    for(size_t i=0;i<size;i++)((uint8_t *)bytes)[i]=(uint8_t)(value>>(8*i));
    return true;
}
bool amd_fch_lpc_mmio_write(struct amd_fch_lpc *d,uint32_t address,const void *bytes,size_t size) {
    if(!bytes || size>4 || !(d->acpi_mmio_decode&2) || address<0xfed80300 || address>=0xfed80400)return false;
    uint32_t value=0;for(size_t i=0;i<size;i++)value|=(uint32_t)((const uint8_t *)bytes)[i]<<(8*i);
    return pm_write(d,address-0xfed80300,(unsigned)size,value);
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
    if(!value || !valid(bus,dev,fn,offset,size) ||
       (!represented(reg) && !((reg==0xa0 || reg==0x6c) && d->configure_spi) && !(reg==0xb8 && d->configure_prefetch)))return false;
    uint32_t word=reg==0xb8?d->prefetch:reg==0xa0?d->spi_bar:reg==0x6c?d->rom_range2:reg==0x48?d->decode:0,mask=size==4?UINT32_MAX:(1u<<(size*8))-1;
    *value=(word>>((offset&3)*8))&mask;return true;
}
bool amd_fch_lpc_config_write(void *ctx,unsigned bus,unsigned dev,unsigned fn,unsigned offset,unsigned size,uint32_t value) {
    struct amd_fch_lpc *d=ctx;unsigned reg=offset&~3u;
    if(!valid(bus,dev,fn,offset,size) ||
       (!represented(reg) && !((reg==0xa0 || reg==0x6c) && d->configure_spi) && !(reg==0xb8 && d->configure_prefetch)))return false;
    uint32_t mask=size==4?UINT32_MAX:(1u<<(size*8))-1;
    if(value&~mask)return false;
    unsigned shift=(offset&3)*8;
    uint32_t candidate=((reg==0xb8?d->prefetch:reg==0xa0?d->spi_bar:reg==0x6c?d->rom_range2:reg==0x48?d->decode:0)&~(mask<<shift))|(value<<shift);
    if(reg==0xb8) {
        if((candidate&~UINT32_C(0x01800000)) || !d->configure_prefetch(d->spi_context,candidate))return false;
        d->prefetch=candidate;return true;
    }
    if(reg==0xa0) {
        /* Base bits31:6 and CS0 ROM enable bit1. Alternate CS, abort and TPM
         * routing controls remain unsupported. */
        if((candidate&61) || !d->configure_spi(d->spi_context,candidate))return false;
        d->spi_bar=candidate;return true;
    }
    if(reg==0x6c) {
        if((candidate&0xffff)<0xff00 || (candidate&0xffff)>(candidate>>16))return false;
        d->rom_range2=candidate;return true;
    }
    uint32_t supported=reg==0x48?PORT80_DECODE|(d->configure_spi?0x10u:0):0;
    if(candidate&~supported)return false;
    if(reg==0x48)d->decode=candidate;
    return true;
}
bool amd_fch_lpc_resume_ready(const struct amd_fch_lpc *d) {
    return !d->pm_decode && !d->lpc_enable && !d->decode && !d->spi_bar && !d->prefetch && d->acpi_mmio_decode==2 && d->rom_range2==UINT32_C(0xffffff00);
}
