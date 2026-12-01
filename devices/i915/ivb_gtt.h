#ifndef CROS_IVB_GTT_H
#define CROS_IVB_GTT_H
#include "crosvm.h"
#include <stdbool.h>
struct ivb_gtt_address {uint64_t physical;uint8_t attributes;};
/* Raw known PTE, page-local offset. attributes preserves bits 3:1 (including
 * GFDT); no cache/coherency policy is inferred. Invalid PTE returns false,
 * not a fabricated CPU-read value or emulated page-fault completion. */
bool ivb_gtt_decode(uint32_t pte,unsigned offset,struct ivb_gtt_address *);
typedef bool (*ivb_gtt_allow)(void *,uint64_t,size_t,bool,uint8_t);
/* Serialized, untiled linear RAM transfer, 1..4096 bytes, possibly two pages.
 * Owner supplies a fully known, coherent host-endian GGTT snapshot (<=2 MiB),
 * freezes it/RAM/vCPUs, establishes aperture/engine gates and performs any
 * required cache/TLB invalidation before calling. This is NOT an MMIO GTT,
 * invalidation register, physical GTT storage, PPGTT or reset model.
 * Mandatory side-effect-free allow callback approves each physical span and
 * its raw attributes, including protected/stolen memory and VT-d policy.
 * Snapshot and host buffer must be outside guest RAM; read output must not
 * overlap snapshot. False leaves RAM and host output unchanged. No partial
 * hardware transaction/error behavior is implied by host preflight. */
bool ivb_gtt_transfer(struct guest_memory *,const uint32_t *entries,size_t count,
                      uint64_t graphics,void *buffer,size_t bytes,bool write,
                      ivb_gtt_allow,void *);
#endif
