#include "../devices/pci/pci_config_mech1.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct endpoint {
    uint8_t config[4096];
    unsigned reads, writes;
    bool allow;
};

static bool endpoint_valid(unsigned bus, unsigned device, unsigned function,
                           unsigned offset, unsigned width) {
    return bus == 17 && device == 5 && function == 3 &&
           offset < 4096 && (width == 1 || width == 2 || width == 4) &&
           width <= 4096 - offset;
}

static bool endpoint_read(void *context, unsigned bus, unsigned device,
        unsigned function, unsigned offset, unsigned width, uint32_t *value) {
    struct endpoint *e = context;
    if (!e->allow || !value ||
        !endpoint_valid(bus, device, function, offset, width)) return false;
    uint32_t result = 0;
    for (unsigned i = 0; i < width; i++)
        result |= (uint32_t)e->config[offset + i] << (i * 8);
    e->reads++;
    *value = result;
    return true;
}

static bool endpoint_write(void *context, unsigned bus, unsigned device,
        unsigned function, unsigned offset, unsigned width, uint32_t value) {
    struct endpoint *e = context;
    if (!e->allow || !endpoint_valid(bus, device, function, offset, width))
        return false;
    for (unsigned i = 0; i < width; i++)
        e->config[offset + i] = (uint8_t)(value >> (i * 8));
    e->writes++;
    return true;
}

static uint32_t select_config(unsigned bus, unsigned device, unsigned function,
                              unsigned offset) {
    return UINT32_C(0x80000000) | ((offset & 0xf00u) << 16) |
           (bus << 16) | (device << 11) | (function << 8) | (offset & 0xfcu);
}

static void test_dword_and_lanes(void) {
    struct endpoint endpoint = {.allow = true};
    struct pci_config_mech1 d;
    pci_config_mech1_init(&d, &endpoint, endpoint_read, endpoint_write);

    uint32_t value = 0;
    assert(pci_config_mech1_io(&d, 0xcf8, 4, false, &value) && value == 0);
    assert(!pci_config_mech1_io(&d, 0xcfc, 4, false, &value));

    value = select_config(17, 5, 3, 0xabc);
    assert(pci_config_mech1_io(&d, 0xcf8, 4, true, &value));
    value = 0;
    assert(pci_config_mech1_io(&d, 0xcf8, 4, false, &value));
    assert(value == select_config(17, 5, 3, 0xabc));

    value = UINT32_C(0x12345678);
    assert(pci_config_mech1_io(&d, 0xcfc, 4, true, &value));
    assert(endpoint.config[0xabc] == 0x78 && endpoint.config[0xabd] == 0x56 &&
           endpoint.config[0xabe] == 0x34 && endpoint.config[0xabf] == 0x12);

    /* A word read uses the corresponding CFC lane and extended register bits. */
    value = select_config(17, 5, 3, 0xabe);
    assert(pci_config_mech1_io(&d, 0xcf8, 4, true, &value));
    value = 0;
    assert(pci_config_mech1_io(&d, 0xcfe, 2, false, &value));
    assert(value == 0x1234);

    value = select_config(17, 5, 3, 0xabc);
    assert(pci_config_mech1_io(&d, 0xcf8, 4, true, &value));
    value = 0x5a;
    assert(pci_config_mech1_io(&d, 0xcff, 1, true, &value));
    assert(endpoint.config[0xabf] == 0x5a);
    assert(endpoint.reads == 1 && endpoint.writes == 2);
}

static void test_failures_are_atomic(void) {
    struct endpoint endpoint = {.allow = true};
    struct pci_config_mech1 d;
    pci_config_mech1_init(&d, &endpoint, endpoint_read, endpoint_write);
    uint32_t value = select_config(17, 5, 3, 0xabc);
    assert(pci_config_mech1_io(&d, 0xcf8, 4, true, &value));
    uint32_t address = d.address;
    unsigned reads = endpoint.reads, writes = endpoint.writes;

    value = 0xabcdef01;
    assert(!pci_config_mech1_io(&d, 0xcf8, 2, true, &value));
    assert(!pci_config_mech1_io(&d, 0xcf9, 1, false, &value));
    assert(!pci_config_mech1_io(&d, 0xcff, 2, false, &value));
    assert(!pci_config_mech1_io(&d, 0xcfd, 2, false, &value));
    assert(!pci_config_mech1_io(&d, 0xcfc, 3, false, &value));
    assert(!pci_config_mech1_io(&d, 0xcfc, 1, true, &value));
    assert(d.address == address && endpoint.reads == reads &&
           endpoint.writes == writes && value == 0xabcdef01);

    /* Reserved address bits are rejected without changing the selector. */
    value = address | UINT32_C(0x10000000);
    assert(!pci_config_mech1_io(&d, 0xcf8, 4, true, &value));
    value = address | 1;
    assert(!pci_config_mech1_io(&d, 0xcf8, 4, true, &value));
    assert(d.address == address);

    /* Unknown function: explicit refusal, no all-ones fake config response. */
    value = select_config(17, 6, 3, 0xabc);
    assert(pci_config_mech1_io(&d, 0xcf8, 4, true, &value));
    value = 0xaabbccdd;
    reads = endpoint.reads;
    assert(!pci_config_mech1_io(&d, 0xcfc, 4, false, &value));
    assert(value == 0xaabbccdd && endpoint.reads == reads);

    /* Disabled config cycles and endpoint rejection also remain explicit. */
    value = select_config(17, 5, 3, 0xabc) & ~UINT32_C(0x80000000);
    assert(pci_config_mech1_io(&d, 0xcf8, 4, true, &value));
    value = 0x11223344;
    assert(!pci_config_mech1_io(&d, 0xcfc, 4, false, &value));
    assert(value == 0x11223344);
    value = select_config(17, 5, 3, 0xabc);
    assert(pci_config_mech1_io(&d, 0xcf8, 4, true, &value));
    endpoint.allow = false;
    assert(!pci_config_mech1_io(&d, 0xcfc, 4, false, &value));
    assert(value == select_config(17, 5, 3, 0xabc));

    pci_config_mech1_reset(&d);
    assert(d.address == 0 && d.context == &endpoint);
    value = 0;
    assert(pci_config_mech1_io(&d, 0xcf8, 4, false, &value) && value == 0);
}

int main(void) {
    test_dword_and_lanes();
    test_failures_are_atomic();
    puts("PCI configuration mechanism #1 address/data lane tests passed");
    return 0;
}
