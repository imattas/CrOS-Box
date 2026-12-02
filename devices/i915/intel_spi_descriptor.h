#ifndef CROS_BOX_INTEL_SPI_DESCRIPTOR_H
#define CROS_BOX_INTEL_SPI_DESCRIPTOR_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
/* Intel 326776-003 5.25.2 and 22.1.23-24. Loaded observability subset.
 * Loading validates signature and component bounds, not every chipset field.
 * No flash permissions, sequencing, clocking or descriptor reload lifecycle.
 * Supported FDSS sections: signature/map (0) and component (1), DWORD only. */
struct intel_spi_descriptor {bool loaded;uint32_t control,map[4],component[3];};
static inline uint32_t intel_descriptor_le32(const uint8_t *p){
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static inline bool intel_spi_descriptor_load(struct intel_spi_descriptor *d,const uint8_t *flash,size_t size){
    if(!flash || size<0x1000 || intel_descriptor_le32(flash+0x10)!=0x0ff0a55a)return false;
    size_t base=(intel_descriptor_le32(flash+0x14)&0xff)<<4;
    if(base<0x20 || base>0x1000-12)return false;
    struct intel_spi_descriptor next={0};
    for(unsigned i=0;i<4;i++)next.map[i]=intel_descriptor_le32(flash+0x10+4*i);
    for(unsigned i=0;i<3;i++)next.component[i]=intel_descriptor_le32(flash+base+4*i);
    next.loaded=true;*d=next;return true;
}
static inline bool intel_spi_descriptor_access(struct intel_spi_descriptor *d,uint32_t offset,unsigned width,bool write,uint32_t *value){
    if(!d->loaded || width!=4)return false;
    if(offset==0xb0){
        if(!write){*value=d->control;return true;}
        unsigned section=(*value>>12)&7,index=(*value>>2)&0x3ff;
        if((*value&~UINT32_C(0x7ffc)) || section>1 || index>=(section?3u:4u))return false;
        d->control=*value;return true;
    }
    if(offset==0xb4 && !write){
        unsigned section=(d->control>>12)&7,index=(d->control>>2)&0x3ff;
        *value=section?d->component[index]:d->map[index];return true;
    }
    return false;
}
#endif
