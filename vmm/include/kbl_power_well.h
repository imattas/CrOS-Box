#ifndef CROS_KBL_POWER_WELL_H
#define CROS_KBL_POWER_WELL_H
#include <stdbool.h>
#include <stdint.h>
/* Logical resource bits: Misc, DDI A/E, B, C, D, PW1, PW2. */
enum kbl_well { KBL_MISC, KBL_DDI_AE, KBL_DDI_B, KBL_DDI_C, KBL_DDI_D, KBL_PW1, KBL_PW2 };
struct kbl_power_well {
    uint8_t request[2],external,state;
    bool fuse_pg0,fuse_pg1;
};
/* Construct an explicitly quiescent configured model: all requesters and wells
 * off, fuse distribution not established. Not a whole-GPU power/reset model.
 * Caller must establish that KVM/debug owners have no outstanding requests. */
void kbl_power_well_init(struct kbl_power_well *);
/* Fuse readiness is reported by its owner, not created by a power request.
 * Only monotonic reports within a powered epoch are supported. PG1 readiness
 * requires PW1 on and expires when PW1 powers off; no FUSE_STATUS register or
 * fuse-reset sequence is synthesized from this owner token. */
bool kbl_power_well_fuses(struct kbl_power_well *,bool pg0,bool pg1);
/* Combined external requester bits, supplied by the KVM/debug owner. Their
 * MMIO registers and reset behavior are not inferred from CTL1/CTL2. */
bool kbl_power_well_external(struct kbl_power_well *,uint8_t);
/* Aligned DWORD CTL1/CTL2. Read-only state bits cannot be changed by writes.
 * Unsupported/reserved accesses fail atomically. Owner serializes all calls
 * and establishes PG0 accessibility and required display sequencing. */
bool kbl_power_well_access(struct kbl_power_well *,uint64_t,unsigned,bool,uint32_t *);
/* Report a real completed transition from the power owner. Only a pending
 * matching target is accepted. This never creates fuse, PLL or PCODE readiness. */
bool kbl_power_well_complete(struct kbl_power_well *,unsigned well,bool enabled);
/* Device-2 FLR retains this control/state model. Global reset of the complete
 * power/fuse/external-owner system is outside this component. */
bool kbl_power_well_flr(struct kbl_power_well *);
#endif
