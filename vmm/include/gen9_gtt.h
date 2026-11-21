#ifndef CROS_GEN9_GTT_H
#define CROS_GEN9_GTT_H
#include "crosvm.h"
#include <stdbool.h>
/* Gen9 client GGTT, Intel KBL Vol5 p75: HAW=39; ignored bits are NOT
 * PPGTT permissions/cache flags or Gen12 local-memory selection. */
bool gen9_gtt_decode(uint64_t pte,unsigned offset,uint64_t *physical);
typedef bool (*gen9_gtt_allow)(void *,uint64_t,size_t,bool);
/* Frozen host-endian snapshot, <=8 MiB, and serialized RAM. Bounded linear
 * transfer (1..4096 bytes), preflighted before any memory effect. Mandatory
 * side-effect-free policy checks handle DMA/protected/stolen-memory access.
 * Caller establishes platform suitability, aperture/engine gates and TLB/
 * cache synchronization. No MMIO, reset, tiling, page-fault or PCI model.
 * False preserves both RAM and output. Snapshot/output must not alias RAM;
 * read output must not overlap snapshot. Invalid entries remain explicit. */
bool gen9_gtt_transfer(struct guest_memory *,const uint64_t *,size_t count,
                      uint64_t graphics,void *,size_t bytes,bool write,
                      gen9_gtt_allow,void *);
#endif
