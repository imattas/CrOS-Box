#ifndef CROS_BOX_INTEL_ME_SEGMENT_H
#define CROS_BOX_INTEL_ME_SEGMENT_H
#include <stdbool.h>
#include <stdint.h>
/* Intel 326769-004 2.5.19-20, D0:F0 70-7F. Models the documented
 * reservation registers, not ME execution, DMA, or firmware communication. */
struct intel_me_segment {uint64_t base,mask;};
static inline void intel_me_uncore_reset(struct intel_me_segment *m){
    *m=(struct intel_me_segment){UINT64_C(0x7ffff00000),0};
}
static inline bool intel_me_config(struct intel_me_segment *m,unsigned offset,unsigned width,
    bool write,bool txt_locked,uint32_t *value){
    if(!m || !value || (width!=1 && width!=2 && width!=4) || offset%width ||
       offset<0x70 || offset>=0x80)return false;
    unsigned lane=(offset-0x70)%8;
    if(width>8-lane)return false;
    uint64_t lanes=(UINT64_C(1)<<(width*8))-1;
    if(write && ((uint64_t)*value&~lanes))return false;
    uint64_t *reg=offset<0x78?&m->base:&m->mask;
    if(write){
        if(!txt_locked && !(m->mask&0x400)){
            uint64_t bits=lanes<<(lane*8);
            uint64_t writable=UINT64_C(0x7ffff00000)|(offset<0x78?0:0xc00);
            *reg=((*reg&~bits)|((uint64_t)*value<<(lane*8)))&writable;
        }
    }else *value=(uint32_t)((*reg>>(lane*8))&lanes);
    return true;
}
/* Decode only the documented contiguous, top-of-TOM reservation. Invalid or
 * incomplete programming rejects without changing output; it does not make
 * the reserved memory available to the host CPU or another bus master. */
static inline bool intel_me_stolen_size(const struct intel_me_segment *m,uint64_t tom,uint64_t *size){
    const uint64_t address_mask=UINT64_C(0x7ffff00000);
    if(!m || !size || !tom || (tom&~address_mask))return false;
    if(!(m->mask&0x800)){*size=0;return true;}
    uint64_t mask=m->mask&address_mask;
    uint64_t inverse=(~mask)&UINT64_C(0x7fffffffff);
    uint64_t length=inverse+1;
    uint64_t base=m->base&mask;
    if((inverse&length) || length>tom || base!=tom-length)return false;
    *size=length;return true;
}
#endif
