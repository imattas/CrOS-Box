#ifndef CROS_BOX_CPUID_OSXSAVE_H
#define CROS_BOX_CPUID_OSXSAVE_H
#include <stdbool.h>
#include <stdint.h>
/* Intel CPUID table 3-19: ECX[27] describes CR4[18], whereas ECX[26]
 * describes XSAVE capability. The caller owns the CPU profile, all other
 * state-dependent fields, CR4 validation, and instruction/state execution.
 * Supply capabilities with OSXSAVE removed deliberately, not a raw snapshot.
 * This helper neither enables CR4 writes nor implements XSAVE/XCR0/AVX. */
static inline bool cpuid_osxsave_ecx(uint32_t capabilities,uint64_t cr4,uint32_t *out){
    const uint32_t xsave=UINT32_C(1)<<26,osxsave=UINT32_C(1)<<27;
    bool enabled=(cr4&(UINT64_C(1)<<18))!=0;
    if(!out || (capabilities&osxsave) || (enabled && !(capabilities&xsave)))return false;
    *out=capabilities|(enabled?osxsave:0);return true;
}
#endif
