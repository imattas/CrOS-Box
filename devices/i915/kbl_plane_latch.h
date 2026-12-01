#ifndef CROS_KBL_PLANE_LATCH_H
#define CROS_KBL_PLANE_LATCH_H
#include "kbl_plane_fetch.h"
struct kbl_plane_latch {
    struct kbl_plane_snapshot programmed,active;
    bool pipe_enabled,armed,surface_pending;
};
/* Host construction using documented zero plane-register defaults and an
 * explicit pipe state. Not a GPU reset, power sequence or interrupt reset.
 * Owner supplies actual pipe/vblank events and PG1 readiness, and serializes
 * calls with memory/PTE access. No clock, prefetch or flip-done is fabricated. */
void kbl_plane_latch_init(struct kbl_plane_latch *,bool pipe_enabled);
/* Plane 1/A aligned DWORD writes for CTL, STRIDE, SIZE, OFFSET and SURF only.
 * Only the fetcher's linear RGB scope, including disabled CTL=0, is accepted.
 * Writes while a surface update awaits vblank are unsupported, not discarded.
 * Ordinary buffered-register reads and flip interrupts remain unsupported. */
bool kbl_plane_latch_write(struct kbl_plane_latch *,uint64_t,unsigned,uint32_t);
bool kbl_plane_latch_read(struct kbl_plane_latch *,uint64_t,unsigned,uint32_t *);
bool kbl_plane_latch_pipe(struct kbl_plane_latch *,bool enabled);
bool kbl_plane_latch_vblank(struct kbl_plane_latch *);
/* Fetch only with an enabled pipe, using ACTIVE values. Output capacity must
 * not overlap any latch state. Existing fetcher memory-policy rules apply. */
bool kbl_plane_latch_fetch(struct kbl_plane_latch *,struct gen9_gtt_window *,
                         struct guest_memory *,unsigned,void *,size_t,gen9_gtt_allow,void *);
#endif
