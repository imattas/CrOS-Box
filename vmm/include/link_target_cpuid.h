#ifndef CROS_BOX_LINK_TARGET_CPUID_H
#define CROS_BOX_LINK_TARGET_CPUID_H
#include "cpuid_osxsave.h"
#include "intel_apic_reset.h"
/* Bounded i5-3427U target-hardware leaf, NOT a complete instruction emulator.
 * Same-SKU published observation: docs/link-cpu-reference.json (CPU #1).
 * Link's published hardware log independently confirms signature 306A9.
 * Static capability transfer between those matching CPUs is an explicit
 * profile inference, not a measured original-Link cold-reset CPUID dump.
 * OSXSAVE is derived, MONITOR uses its documented enabled reset state, and
 * APIC identity/enable must match the bound reset model. All MISC_ENABLE and
 * APIC writes must remain unsupported while this reset-only provider is used.
 * The interpreter stops on unimplemented instructions, even when the target
 * advertises them. Do not reuse this as a WHP execution-capability ceiling.
 */
static inline bool link_target_cpuid(uint32_t leaf,uint32_t subleaf,uint32_t cr4,
                                      const struct intel_apic_reset *apic,uint32_t out[4]){
    (void)subleaf; /* Intel CPUID table 3-17: leaf 1 has no subleaf selector. */
    if(!out || !apic || leaf!=1 || apic->id!=0 || apic->base!=UINT64_C(0xfee00900) ||
       (cr4&~UINT32_C(0x204)))return false;
    /* Observed ECX 7FBAE3FF with live OSXSAVE removed. No feature masking to
     * force a firmware branch. The current interpreter cannot enable OSXSAVE. */
    uint32_t ecx;
    if(!cpuid_osxsave_ecx(UINT32_C(0x77bae3ff),cr4,&ecx))return false;
    out[0]=0x000306a9;out[1]=0x00100800;out[2]=ecx;out[3]=0xbfebfbff;return true;
}
#endif
