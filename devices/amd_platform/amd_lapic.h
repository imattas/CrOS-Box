#ifndef CROS_BOX_AMD_LAPIC_H
#define CROS_BOX_AMD_LAPIC_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define AMD_APIC_BAR UINT32_C(0x1b)
#define AMD_APIC_BASE_MASK UINT64_C(0x0000fffffffff000)
/* Partial xAPIC configuration, single core. No interrupts, timer, LVT, IPI,
 * version capabilities, SMI/NMI/INIT handling or x2APIC semantics yet. */
struct amd_lapic { uint64_t bar;uint8_t id,tpr,svr; };
/* AMD OSRR reset: FEE00000, hardware disabled, SVR=FF. ID/BSC are explicit
 * diagnostic topology inputs, not a reproduction of PSP initialization. */
void amd_lapic_init(struct amd_lapic *,uint8_t id,bool bootstrap);
bool amd_lapic_configure(struct amd_lapic *,uint64_t);
bool amd_lapic_contains(const struct amd_lapic *,uint64_t);
bool amd_lapic_read(const struct amd_lapic *,uint64_t,void *,size_t);
bool amd_lapic_write(struct amd_lapic *,uint64_t,const void *,size_t);
/* S3 remains unsupported once device configuration/activation needs saving.
 * Base/BSC MSR restoration is handled separately by the platform. */
bool amd_lapic_resume_ready(const struct amd_lapic *);
#endif
