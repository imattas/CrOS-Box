#include "atlas_i915_identity.h"

static bool valid_width(unsigned offset, unsigned width) {
    return (width == 1 || width == 2 || width == 4) &&
           !(offset & (width - 1)) && offset <= 256 - width;
}

bool atlas_i915_bdf_matches(uint32_t address) {
    /* Public Pixelbook Go kernel trace identifies i915 at 0000:00:02.0. */
    return (address & UINT32_C(0x80ffff00)) == UINT32_C(0x80001000);
}

bool atlas_i915_config_read(unsigned offset, unsigned width, uint32_t *out) {
    static const uint8_t id[4] = {0x86, 0x80, 0x1c, 0x59};
    uint32_t value = 0;
    if (!out || !valid_width(offset, width)) return false;

    if (offset < sizeof id && width <= sizeof id - offset) {
        for (unsigned i = 0; i < width; ++i)
            value |= (uint32_t)id[offset + i] << (8 * i);
        *out = value;
        return true;
    }

    /* A published physical Pixelbook Go (Atlas) PCI enumeration reports
     * class 0x030000 for 00:02.0 / 8086:591c: prog-if 00, subclass 00,
     * base class 03. Keep this profile scoped to that observed tuple. */
    if (offset == 0x09 && width == 1) {
        *out = 0x00;
        return true;
    }
    if (offset == 0x0a && width == 2) {
        *out = 0x0300;
        return true;
    }
    if (offset == 0x0a && width == 1) {
        *out = 0x00;
        return true;
    }
    if (offset == 0x0b && width == 1) {
        *out = 0x03;
        return true;
    }
    return false;
}

bool atlas_i915_config_write(unsigned offset, unsigned width, uint32_t value) {
    (void)offset;
    (void)width;
    (void)value;
    /* Identity evidence does not define reset or writable configuration. */
    return false;
}
