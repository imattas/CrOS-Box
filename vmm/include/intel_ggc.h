#ifndef CROS_BOX_INTEL_GGC_H
#define CROS_BOX_INTEL_GGC_H
#include <stdbool.h>
#include <stdint.h>
/* Intel 326769-004 section 2.5.13, D0:F0 50-51h. Register owner only:
 * DEVEN, VGA routing/class code and DRAM reservations belong to the platform.
 * Uncore reset is explicit; no AHCI reset or S3 event resets this owner. */
struct intel_ggc {uint16_t value;};
static inline void intel_ggc_uncore_reset(struct intel_ggc *g){g->value=0x28;}
static inline bool intel_ggc_config(struct intel_ggc *g,unsigned offset,unsigned width,
    bool write,bool txt_locked,uint32_t *value){
    if(!g || !value || (width!=1 && width!=2) || offset<0x50 || offset>0x51 ||
       offset%width || width>0x52-offset)return false;
    uint32_t lanes=width==1?0xff:0xffff;
    unsigned shift=(offset-0x50)*8;
    if(write){
        if(*value&~lanes)return false;
        if(!txt_locked && !(g->value&1)){
            uint32_t next=(g->value&~(lanes<<shift))|(*value<<shift);
            /* Bit 14 is explicitly RW-L despite being reserved. Preserve its
             * readback; do not infer functional effects from its access type. */
            g->value=(uint16_t)(next&0x43fb);
        }
    }else *value=(g->value>>shift)&lanes;
    return true;
}
/* Raw documented size decoding, not a permission or complete board-layout
 * check. BIOS must separately enforce IVD/GMS/DEVEN constraints. Unsupported
 * encodings leave BOTH outputs untouched. Lock does not change the sizes. */
static inline bool intel_ggc_sizes(const struct intel_ggc *g,uint64_t *dsm,uint64_t *gsm){
    if(!g || !dsm || !gsm)return false;
    unsigned graphics=(g->value>>3)&31,table=(g->value>>8)&3;
    if((g->value&0x4000) || graphics>17 || table==3)return false;
    *dsm=(graphics==17?UINT64_C(1024):graphics*32)*1024*1024;
    *gsm=(uint64_t)table*1024*1024;
    return true;
}
#endif
