#ifndef CROS_BOX_INTEL_SOFT_RESET_H
#define CROS_BOX_INTEL_SOFT_RESET_H
#include <stdbool.h>
#include <stdint.h>
/* Intel 326776-003 22.1.29–31. SPIBAR-relative DWORD subset.
 * Zero construction selects the documented register defaults, NOT a default
 * processor strap value. No reset request, bus message or CPU ratio is applied. */
struct intel_soft_reset {uint32_t lock,select,data;};
static inline bool intel_soft_reset_access(struct intel_soft_reset *s,uint32_t offset,
                                           unsigned width,bool write,uint32_t *value){
    if(!s || !value || width!=4)return false;
    uint32_t *reg,mask;
    switch(offset){
    case 0xf0:reg=&s->lock;mask=1;break;
    case 0xf4:reg=&s->select;mask=1;break;
    case 0xf8:reg=&s->data;mask=0x3fff;break;
    default:return false;
    }
    if(!write){*value=*reg;return true;}
    if(*value&~mask)return false; /* reserved-field writes outside modeled subset */
    if(!s->lock)*reg=*value;
    return true;
}
/* Owner calls after a real CF9 reset event. It must first capture/send the
 * selected strap and implement the actual reset. This is not that reset. */
static inline void intel_soft_reset_cf9(struct intel_soft_reset *s){s->lock=0;}
/* Field-level resume-well clearing only. Not a complete RSMRST handler:
 * this operation makes no claim about the lock's RSMRST domain or other state. */
static inline void intel_soft_reset_clear_resume_fields(struct intel_soft_reset *s){
    s->select=0;s->data=0;
}
/* Resolve data for a future Set_Strap transport. Unknown processor defaults
 * reject without inventing zero; no delivery or frequency transition implied. */
static inline bool intel_soft_reset_strap(const struct intel_soft_reset *s,bool default_known,
                                          uint16_t default_data,uint16_t *out){
    if(!s || !out)return false;
    if(s->select){*out=(uint16_t)s->data;return true;}
    if(!default_known || (default_data&0xc000))return false;
    *out=default_data;return true;
}
#endif
