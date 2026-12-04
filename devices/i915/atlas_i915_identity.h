#ifndef CROS_BOX_ATLAS_I915_IDENTITY_H
#define CROS_BOX_ATLAS_I915_IDENTITY_H

#include <stdbool.h>
#include <stdint.h>

/* Identity-only PCI view bounded to the observed Atlas 8086:591c device.
 * BARs, command bits, revision, and device registers remain unsupported. */
bool atlas_i915_bdf_matches(uint32_t config_address);
bool atlas_i915_config_read(unsigned offset, unsigned width, uint32_t *out);
bool atlas_i915_config_write(unsigned offset, unsigned width, uint32_t value);

#endif
