#ifndef CROS_GEN9_FENCES_H
#define CROS_GEN9_FENCES_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
struct gen9_fences { uint64_t value[32]; };
/* Full reset clears; graphics reset retains. Owner must serialize and quiesce
 * outstanding accesses before invoking reset or permitting register writes. */
void gen9_fences_reset(struct gen9_fences *,bool full);
/* BAR0-relative aligned dwords only. MBZ/invalid enabled geometry rejected.
 * Writes require quiescence: no simulated completion of pending accesses.
 * Owner excludes active TXT restrictions. No trusted-mode behavior. */
bool gen9_fences_access(struct gen9_fences *,bool quiescent,uint64_t,unsigned,bool,uint32_t *);
bool gen9_fences_untiled(const struct gen9_fences *,uint64_t,size_t);
/* Gen9 X/Y CPU detiling, no legacy GPU bit-6 swizzle. A single byte result.
 * Ambiguous overlapping ranges, malformed state and partial tile-row escapes
 * fail unchanged; output must not alias the bank. */
bool gen9_fences_translate(const struct gen9_fences *,uint64_t,uint64_t *);
#endif
