#ifndef CROS_BOX_INTEL_RESERVED_LAYOUT_H
#define CROS_BOX_INTEL_RESERVED_LAYOUT_H
#include "intel_dram_boundaries.h"
#include "intel_ggc.h"
/* Intel 326769-004 sections 2.3.2.2, 2.5.13, 2.5.33-36.
 * Cross-register geometry only. Does not select a board profile, authorize
 * memory accesses, infer SMRAM/IGD enablement or validate TSEG size support.
 * CPU SMRR/SMM/cache policy and DMA protection must be checked separately. */
struct intel_reserved_layout {
    uint64_t dsm_base,dsm_end,gsm_base,gsm_end,tseg_base,tseg_end;
};
static inline bool intel_reserved_layout_decode(const struct intel_dram_boundaries *b,
    const struct intel_ggc *g,struct intel_reserved_layout *out){
    if(!b || !g || !out)return false;
    uint64_t dsm,gsm;
    if(!intel_ggc_sizes(g,&dsm,&gsm))return false;
    uint64_t top=b->value[7]&UINT64_C(0xfff00000);
    uint64_t data=b->value[4]&UINT64_C(0xfff00000);
    uint64_t table=b->value[5]&UINT64_C(0xfff00000);
    uint64_t tseg=b->value[6]&UINT64_C(0xfff00000);
    /* Ignore register locks, never subtract them as address bits. Require
     * documented 8 MiB TSEG base alignment, even for empty geometry. */
    if(!top || dsm>top || data!=top-dsm || gsm>data || table!=data-gsm ||
       tseg>table || (tseg&UINT64_C(0x7fffff)))return false;
    *out=(struct intel_reserved_layout){data,top,table,data,tseg,table};
    return true;
}
#endif
