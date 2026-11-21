#ifndef CROS_KBL_PLANE_FETCH_H
#define CROS_KBL_PLANE_FETCH_H
#include "gen9_gtt_window.h"
/* Already-active KBL plane values, supplied by the display owner, not pending
 * MMIO writes. No latch, clock, power, reset, prefetch or completion semantics.
 * Only linear, nonrotated, uncompressed 32-bit RGB with gamma/CSC/key/alpha off.
 * Surface is 256 KiB aligned. Calls and memory/policy/PTE state are serialized.
 * Returns raw source pixel bytes (BGRX or RGBX according to control bit 20).
 * No blending, conversion, pipe clipping or host presentation is performed. */
struct kbl_plane_snapshot { uint32_t control,stride,size,offset,surface; };
/* Exactly one visible source row. Output capacity may exceed width*4; trailing
 * bytes are untouched. Failure preserves all output. Buffers must not alias
 * RAM, snapshot, memory descriptor or opaque GGTT storage. The access policy
 * must be side-effect-free and must reject forbidden physical memory reads. */
bool kbl_plane_fetch_line(const struct kbl_plane_snapshot *,struct gen9_gtt_window *,
                          struct guest_memory *,unsigned row,void *,size_t capacity,
                          gen9_gtt_allow,void *);
#endif
