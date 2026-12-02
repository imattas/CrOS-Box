#ifndef CROS_BOX_INTEL_MISC_H
#define CROS_BOX_INTEL_MISC_H
#include <stdbool.h>
#include <stdint.h>

/* Partial 06_3AH IA32_MISC_ENABLE model, not a CPU profile. Its owner must
 * establish the other fields and their backend semantics before attachment.
 * Only CPUID-limit transitions are implemented. Unsupported means stop the
 * emulator, not inject #GP or acknowledge an unimplemented write. */
#define INTEL_MISC_CPUID_LIMIT (UINT64_C(1)<<22)
#define INTEL_MISC_PRESERVE_BIT3 (UINT64_C(1)<<3)
struct intel_misc {
    uint64_t value;
    uint64_t preserved_mask;
    uint32_t basic_max;
    bool initialized;
};
enum intel_misc_result { INTEL_MISC_OK, INTEL_MISC_INVALID, INTEL_MISC_UNSUPPORTED };

/* Explicit initial snapshot, not a guessed reset or original-firmware value.
 * Reinitialization is owner-directed lifecycle replacement. Failures do not
 * change the prior state. Basic max must be in [3,255]. */
enum intel_misc_result intel_misc_init(struct intel_misc *state,uint64_t snapshot,uint32_t basic_max);
/* Opt-in preservation of a source-backed opaque initial bit. Currently only
 * bit 3 is admitted, based on the published same-CPU Dell observation. This
 * does not assign thermal semantics, authorize transitions, or select a Link
 * firmware value. The owner must retain provenance and feature consistency.
 * All other opaque masks are rejected; strict init uses a zero mask. */
enum intel_misc_result intel_misc_init_preserved(struct intel_misc *state,uint64_t snapshot,
    uint32_t basic_max,uint64_t preserved_mask);
enum intel_misc_result intel_misc_read(const struct intel_misc *state,uint64_t *value);
enum intel_misc_result intel_misc_write(struct intel_misc *state,uint64_t value);
/* Applies only to leaf 0 EAX; caller supplies its unmodified profile maximum.
 * This is not a complete CPUID dispatcher (especially out-of-range leaves). */
enum intel_misc_result intel_misc_leaf0(const struct intel_misc *state,uint32_t *eax);
#endif
