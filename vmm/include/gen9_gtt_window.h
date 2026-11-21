#ifndef CROS_GEN9_GTT_WINDOW_H
#define CROS_GEN9_GTT_WINDOW_H
#include "gen9_gtt.h"
struct gen9_gtt_window;
/* Host-private GSM representation, not a guest physical RAM alias.
 * Sizes accepted by the pinned x86-64 driver's GGMS decoding: 2/4/8 MiB.
 * Owner establishes physical reservation, PCI decode, power and cache/TLB
 * ordering. Contents start UNKNOWN, not a fabricated zero/reset value.
 * Calls are serialized with memory, CPU and engine activity. */
struct gen9_gtt_window *gen9_gtt_window_create(size_t gsm_bytes);
void gen9_gtt_window_destroy(struct gen9_gtt_window *);
/* Check that a host buffer does not overlap opaque window storage. For bus
 * adapters that route other registers while sharing this allocation. */
bool gen9_gtt_window_disjoint(const struct gen9_gtt_window *,const void *,size_t);
/* BAR0 relative [8 MiB,16 MiB), aligned qwords only. Other widths, unknown
 * reads, unbacked offsets and all non-GTT registers explicitly fail.
 * PTE writes complete synchronously; there is no translation cache.
 * This does NOT handle GFX_FLSH_CNTL, its ordering, or hardware resets. */
bool gen9_gtt_window_access(struct gen9_gtt_window *,uint64_t offset,
                            unsigned width,bool write,uint64_t *value);
/* Known entries only; owner must establish required invalidation ordering
 * before using this internal transfer operation. Not an ungated CPU BAR. */
bool gen9_gtt_window_transfer(struct gen9_gtt_window *,struct guest_memory *,
                             uint64_t,void *,size_t,bool,gen9_gtt_allow,void *);
/* One graphics address per byte, 1..4096 bytes. Preflight all mappings and
 * policy checks before copying; allows detiled noncontiguous access.
 * Addresses, output, window and RAM must not alias. Calls stay serialized. */
bool gen9_gtt_window_scatter(struct gen9_gtt_window *,struct guest_memory *,
                            const uint64_t *,void *,size_t,bool,gen9_gtt_allow,void *);
#endif
