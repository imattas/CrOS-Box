#ifndef CROS_KBL_DISPLAY_DOMAIN_H
#define CROS_KBL_DISPLAY_DOMAIN_H
#include "kbl_plane_latch.h"
#include "kbl_power_well.h"
struct kbl_display_domain;
/* Standalone configured domain, not a PCI function or whole-GPU reset. PG0
 * accessibility and serialized calls are owner preconditions. Starts with all
 * requests/resources off, no external holds and no known plane snapshot. */
struct kbl_display_domain *kbl_display_domain_create(void);
void kbl_display_domain_destroy(struct kbl_display_domain *);
bool kbl_display_domain_fuses(struct kbl_display_domain *,bool,bool);
bool kbl_display_domain_external(struct kbl_display_domain *,uint8_t);
bool kbl_display_domain_complete(struct kbl_display_domain *,unsigned,bool);
/* Owner supplies a verified plane snapshot after PG1 becomes ready. This is not
 * an emulated reset or automatic restoration. A snapshot cannot replace a live
 * binding. PW1 power-off invalidates it until the next explicit handoff. */
bool kbl_display_domain_bind(struct kbl_display_domain *,const struct kbl_plane_latch *);
/* CTL1/CTL2 and the six supported plane-1/A register addresses, dword only.
 * PG1-off plane reads return zero and writes are dropped per PRM. Other unknown
 * accesses fail even when off. PG1-on uses existing latch scope/readback rules. */
bool kbl_display_domain_access(struct kbl_display_domain *,uint64_t,unsigned,bool,uint32_t *);
bool kbl_display_domain_pipe(struct kbl_display_domain *,bool);
bool kbl_display_domain_vblank(struct kbl_display_domain *);
bool kbl_display_domain_fetch(struct kbl_display_domain *,struct gen9_gtt_window *,
    struct guest_memory *,unsigned,void *,size_t,gen9_gtt_allow,void *);
#endif
