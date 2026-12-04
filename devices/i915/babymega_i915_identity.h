#ifndef CROS_BOX_BABYMEGA_I915_IDENTITY_H
#define CROS_BOX_BABYMEGA_I915_IDENTITY_H

#include <stdbool.h>
#include <stdint.h>

/* Narrow identity-only view for the ASUS CX1100CNA/Babymega candidate.
 * Other PCI configuration fields remain explicit stops until their reset
 * and platform contracts are established. */
bool babymega_i915_bdf_matches(uint32_t config_address);
bool babymega_i915_config_read(unsigned offset, unsigned width, uint32_t *out);
bool babymega_i915_config_write(unsigned offset, unsigned width, uint32_t value);

#endif
