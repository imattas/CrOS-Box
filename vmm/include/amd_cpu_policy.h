#ifndef CROS_AMD_CPU_POLICY_H
#define CROS_AMD_CPU_POLICY_H
/* Opt-in reduced AMD capability profile. No instruction feature, CPU identity,
 * MSR result, or timer value is substituted. See docs/eve-cpu-contract.md.
 * Include WinHvPlatform.h first. */
static inline void amd_conservative_cpuid(WHV_X64_CPUID_RESULT2 policy[2]) {
    policy[0]=(WHV_X64_CPUID_RESULT2){0};
    policy[0].Function=0x80000001;policy[0].Mask.Ecx=1u<<9;
    policy[1]=(WHV_X64_CPUID_RESULT2){0};
    policy[1].Function=0x80000007;policy[1].Mask.Edx=1u<<8;
}
#endif
