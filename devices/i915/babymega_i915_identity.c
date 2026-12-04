#include "babymega_i915_identity.h"

static bool valid_width(unsigned offset, unsigned width) {
    return (width == 1 || width == 2 || width == 4) &&
           !(offset & (width - 1)) && offset <= 256 - width;
}

bool babymega_i915_bdf_matches(uint32_t address) {
    /* CF8 format: bus 0, device 2, function 0. */
    return (address & UINT32_C(0x80ffff00)) == UINT32_C(0x80001000);
}

bool babymega_i915_config_read(unsigned offset, unsigned width, uint32_t *out) {
    static const uint8_t id[4] = {0x86, 0x80, 0x85, 0x5a};
    uint32_t value = 0;
    if (!out || !valid_width(offset, width)) return false;

    /* Exact product evidence identifies Celeron N3350 graphics as 8086:5a85. */
    if (offset < sizeof id && width <= sizeof id - offset) {
        for (unsigned i = 0; i < width; ++i)
            value |= (uint32_t)id[offset + i] << (8 * i);
        *out = value;
        return true;
    }

    /* The exact kernel's i915 PCI alias establishes base class 0x03 only.
     * Subclass, programming interface and revision are deliberately unknown. */
    if (offset == 0x0b && width == 1) {
        *out = 0x03;
        return true;
    }
    return false;
}

bool babymega_i915_config_write(unsigned offset, unsigned width, uint32_t value) {
    (void)offset;
    (void)width;
    (void)value;
    /* BARs, command bits and all other writable fields lack a verified
     * Babymega resource/reset contract in this identity-only component. */
    return false;
}
