#include "intel_reserved_layout.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
    struct intel_dram_boundaries b;intel_dram_uncore_reset(&b);
    struct intel_ggc g;intel_ggc_uncore_reset(&g);
    /* Synthetic layout with 506 MiB TOLUD: 32 MiB DSM, 2 MiB GSM,
     * 8 MiB TSEG. Not an observation of physical Link register values. */
    b.value[7]=0x1fa00000;b.value[4]=0x1da00000;b.value[5]=0x1d800000;b.value[6]=0x1d000000;
    g.value=0x208;
    struct intel_reserved_layout r;
    assert(intel_reserved_layout_decode(&b,&g,&r));
    assert(r.dsm_base==0x1da00000 && r.dsm_end==0x1fa00000);
    assert(r.gsm_base==0x1d800000 && r.gsm_end==0x1da00000);
    assert(r.tseg_base==0x1d000000 && r.tseg_end==0x1d800000);
    /* Lock bits must never shift a boundary or shrink the calculated range. */
    for(unsigned i=4;i<8;i++)b.value[i]|=1;
    g.value|=1;struct intel_reserved_layout locked;
    assert(intel_reserved_layout_decode(&b,&g,&locked));
    assert(!memcmp(&r,&locked,sizeof r));
    struct intel_reserved_layout sentinel={1,2,3,4,5,6};
    struct intel_dram_boundaries good=b;
    for(unsigned i=4;i<8;i++){
        b=good;b.value[i]+=0x100000;r=sentinel;
        assert(!intel_reserved_layout_decode(&b,&g,&r));
        assert(!memcmp(&r,&sentinel,sizeof r));
    }
    b=good;b.value[6]=b.value[5]+0x100000;r=sentinel;
    assert(!intel_reserved_layout_decode(&b,&g,&r));
    b=good;g.value=0x218;assert(!intel_reserved_layout_decode(&b,&g,&r));
    g.value=0x308;assert(!intel_reserved_layout_decode(&b,&g,&r));
    /* A 1 GiB encoding is not the old firmware's 17 * 32 MiB formula. */
    b.value[7]=0x80000000;b.value[4]=0x40000000;b.value[5]=0x40000000;b.value[6]=0x3f800000;
    g.value=0x88;assert(intel_reserved_layout_decode(&b,&g,&r));
    assert(r.dsm_end-r.dsm_base==UINT64_C(0x40000000));
    b.value[4]=0x5e000000;assert(!intel_reserved_layout_decode(&b,&g,&r));
    /* Guard subtraction before computing bases. */
    b.value[7]=0x100000;b.value[4]=0;b.value[5]=0;b.value[6]=0;
    assert(!intel_reserved_layout_decode(&b,&g,&r));
    b.value[4]=0x100000;g.value=0x202;
    assert(!intel_reserved_layout_decode(&b,&g,&r));
    /* Empty ranges are geometry, not proof graphics/TSEG is enabled/disabled. */
    g.value=2;b.value[4]=b.value[5]=b.value[6]=b.value[7]=0x800000;
    assert(intel_reserved_layout_decode(&b,&g,&r));
    assert(r.dsm_base==r.dsm_end && r.gsm_base==r.gsm_end && r.tseg_base==r.tseg_end);
    assert(!intel_reserved_layout_decode(NULL,&g,&r));
    assert(!intel_reserved_layout_decode(&b,NULL,&r));
    assert(!intel_reserved_layout_decode(&b,&g,NULL));
    puts("Intel GGC/boundary reservation geometry, locks and mismatch rejection passed");
}
