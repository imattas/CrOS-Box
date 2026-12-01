#ifndef CROS_GEN8_PPGTT_H
#define CROS_GEN8_PPGTT_H
#include "crosvm.h"
#include <stdbool.h>
#include <stdint.h>

/* Kaby Lake/Eve advertises full 48-bit virtual addressing, while its pinned
 * i915 device profile has a 39-bit DMA mask.  This bounded component supports
 * the documented 4 KiB PML4->PDPT->PD->PT walk only.  Huge-page entries,
 * malformed physical addresses and missing entries fail explicitly. */
bool gen8_ppgtt_translate(const struct guest_memory *,uint64_t root,
                          uint64_t virtual_address,uint64_t *physical);
#endif
