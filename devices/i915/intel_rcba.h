#ifndef CROS_BOX_INTEL_RCBA_H
#define CROS_BOX_INTEL_RCBA_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
/* Intel 326776-003 13.1.40, D31:F0 F0-F3. Initial zero is reset-disabled.
 * Only DWORD configuration accesses supported; reserved nonzero bits reject.
 * Decoding does not supply registers or resolve overlapping device mappings.
 * Caller must establish bus ownership before committing an enabled mapping. */
struct intel_rcba {uint32_t value;};
static inline bool intel_rcba_config(struct intel_rcba *r,unsigned width,bool write,uint32_t *value){
    if(width!=4)return false;
    if(write){if(*value&0x3ffe)return false;r->value=*value;}
    else *value=r->value;
    return true;
}
static inline bool intel_rcba_decode(const struct intel_rcba *r,uint32_t address,size_t size,uint32_t *offset){
    uint32_t base=r->value&0xffffc000u;
    if(!(r->value&1) || !size || address<base)return false;
    uint32_t delta=address-base;
    if(delta>=0x4000 || size>0x4000-delta)return false;
    *offset=delta;return true;
}
#endif
