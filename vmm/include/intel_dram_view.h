#ifndef CROS_BOX_INTEL_DRAM_VIEW_H
#define CROS_BOX_INTEL_DRAM_VIEW_H
#include "intel_dram_boundaries.h"
#include "intel_me_segment.h"
#include "crosvm.h"
/* Normal-DRAM view, Intel 326769-004 sections 2.3.4.4-5.
 * Not a complete address-space router: callers handle MMIO, PAM, SMRAM,
 * caching and faults separately. NULL means unsupported/not permitted, never
 * an invitation to retry the same address against flat RAM.
 * Backing bytes are indexed by physical DRAM address (before reclaim).
 * ME exclusion is decoded from the current MESEG register owner. allow must check
 * the whole transaction's board/initiator-specific permissions/reservations.
 * The bank, backing and policy must remain stable throughout this call. */
struct intel_dram_view {
    const struct intel_dram_boundaries *boundaries;
    struct guest_memory *backing;
    const struct intel_me_segment *me;
    bool (*allow)(void *,uint64_t logical,uint64_t physical,size_t,bool write);
    void *context;
};
static inline void *intel_dram_ptr(const struct intel_dram_view *v,uint64_t address,
    size_t length,bool write){
    const uint64_t four_gb=UINT64_C(0x100000000);
    if(!v || !v->boundaries || !v->backing || !v->allow || !length ||
       length-1>UINT64_MAX-address)return NULL;
    const struct intel_dram_boundaries *b=v->boundaries;
    uint64_t tom=b->value[2]&UINT64_C(0x7ffff00000);
    uint64_t tolud=b->value[7]&UINT64_C(0xfff00000);
    uint64_t touud=b->value[3]&UINT64_C(0x7ffff00000);
    uint64_t base=b->value[0]&UINT64_C(0xffff00000);
    uint64_t limit=b->value[1]&UINT64_C(0xffff00000);
    uint64_t me_size;
    if(!tom || tom>v->backing->size || !intel_me_stolen_size(v->me,tom,&me_size) ||
       me_size>=tom)return NULL;
    uint64_t usable=tom-me_size;
    uint64_t low_top=usable<four_gb?usable:four_gb;
    if(!tolud || tolud>low_top)return NULL;
    bool reclaim=base<=limit;
    uint64_t end=limit+UINT64_C(0x100000);
    if(reclaim){
        /* Published BIOS restrictions: reclaim exactly the physical DRAM
         * hidden by the low MMIO hole; never alias usable high DRAM. */
        if(base<four_gb || base<usable || end-base!=low_top-tolud || touud!=end)return NULL;
    }else{
        /* Both zero and 4 GiB encode no high DRAM for a sub-4 GiB layout.
         * Other incomplete programming states remain unsupported. */
        if(usable>four_gb ? touud!=usable : (touud!=0 && touud!=four_gb))return NULL;
    }
    if(!intel_dram_boundary_contains(b,address,length))return NULL;
    uint64_t physical=address;
    if(reclaim && address>=base && address<end){
        if(length>end-address)return NULL;
        physical=tolud+(address-base);
    }
    /* Also rejects holes below REMAPBASE and transactions crossing from
     * direct high memory into a discontinuous reclaimed backing interval. */
    if(physical>=usable || length>usable-physical)return NULL;
    void *pointer=guest_ptr(v->backing,physical,length);
    if(!pointer || !v->allow(v->context,address,physical,length,write))return NULL;
    return pointer;
}
#endif
