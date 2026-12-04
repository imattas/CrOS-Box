#include "../devices/i915/babymega_i915_identity.h"
#include <assert.h>
#include <stdio.h>

static uint32_t read_config(unsigned offset, unsigned width) {
    uint32_t value = UINT32_MAX;
    assert(babymega_i915_config_read(offset, width, &value));
    return value;
}

int main(void) {
    assert(babymega_i915_bdf_matches(UINT32_C(0x80001000)));
    assert(babymega_i915_bdf_matches(UINT32_C(0x80001008)));
    assert(!babymega_i915_bdf_matches(UINT32_C(0x80001800)));
    assert(!babymega_i915_bdf_matches(UINT32_C(0x80001100)));
    assert(read_config(0, 4) == UINT32_C(0x5a858086));
    assert(read_config(0, 2) == UINT32_C(0x8086));
    assert(read_config(2, 2) == UINT32_C(0x5a85));
    assert(read_config(0, 1) == UINT32_C(0x86));
    assert(read_config(3, 1) == UINT32_C(0x5a));
    assert(read_config(0x0b, 1) == UINT32_C(0x03));

    /* APL identity did not establish revision, subclass, prog-if or BARs. */
    uint32_t unchanged = UINT32_C(0xa5a5a5a5);
    assert(!babymega_i915_config_read(0x08, 4, &unchanged));
    assert(unchanged == UINT32_C(0xa5a5a5a5));
    assert(!babymega_i915_config_read(0x0a, 2, &unchanged));
    assert(!babymega_i915_config_read(0x10, 4, &unchanged));
    assert(!babymega_i915_config_read(0x100, 1, &unchanged));
    assert(!babymega_i915_config_read(0x00, 0, &unchanged));
    assert(!babymega_i915_config_read(0x01, 2, &unchanged));
    assert(!babymega_i915_config_read(0x00, 8, &unchanged));
    assert(!babymega_i915_config_read(0x00, 4, NULL));
    assert(!babymega_i915_config_write(0x04, 2, 2));
    assert(!babymega_i915_config_write(0x10, 4, UINT32_C(0xd0000000)));

    puts("Babymega i915 PCI identity and explicit unknown-field stops passed");
    return 0;
}
