#include "pci_config_mech1.h"
#include <string.h>

#define PCI_CONFIG_ADDRESS_PORT UINT16_C(0x0cf8)
#define PCI_CONFIG_DATA_FIRST   UINT16_C(0x0cfc)
#define PCI_CONFIG_DATA_LAST    UINT16_C(0x0cff)
#define PCI_CONFIG_ENABLE       UINT32_C(0x80000000)
/* Type-1 address: enable, register[11:8], bus, device, function, reg[7:2]. */
#define PCI_CONFIG_ADDRESS_MASK UINT32_C(0x8ffffffc)

void pci_config_mech1_init(struct pci_config_mech1 *d, void *context,
        bool (*read)(void *, unsigned, unsigned, unsigned, unsigned, unsigned,
                     uint32_t *),
        bool (*write)(void *, unsigned, unsigned, unsigned, unsigned, unsigned,
                      uint32_t)) {
    if (!d) return;
    memset(d, 0, sizeof *d);
    d->context = context;
    d->read = read;
    d->write = write;
}

void pci_config_mech1_reset(struct pci_config_mech1 *d) {
    if (d) d->address = 0;
}

static uint32_t width_mask(unsigned width) {
    if (width == 1) return UINT32_C(0xff);
    if (width == 2) return UINT32_C(0xffff);
    if (width == 4) return UINT32_MAX;
    return 0;
}

bool pci_config_mech1_io(struct pci_config_mech1 *d, uint16_t port,
        unsigned width, bool write, uint32_t *value) {
    if (!d || !value) return false;

    if (port == PCI_CONFIG_ADDRESS_PORT) {
        if (width != 4) return false;
        if (!write) {
            *value = d->address;
            return true;
        }
        if (*value & ~PCI_CONFIG_ADDRESS_MASK) return false;
        d->address = *value;
        return true;
    }

    if (port < PCI_CONFIG_DATA_FIRST || port > PCI_CONFIG_DATA_LAST ||
        !(d->address & PCI_CONFIG_ENABLE)) return false;

    uint32_t mask = width_mask(width);
    unsigned lane = (unsigned)(port - PCI_CONFIG_DATA_FIRST);
    if (!mask || (lane & (width - 1)) || lane + width > 4 ||
        (write && (*value & ~mask))) return false;

    unsigned bus = (d->address >> 16) & 0xff;
    unsigned device = (d->address >> 11) & 0x1f;
    unsigned function = (d->address >> 8) & 7;
    unsigned offset = ((d->address >> 16) & 0x0f00) |
                      (d->address & 0xfc) | lane;
    if (write) {
        if (!d->write) return false;
        return d->write(d->context, bus, device, function, offset, width,
                        *value);
    }

    if (!d->read) return false;
    uint32_t result = 0;
    if (!d->read(d->context, bus, device, function, offset, width, &result) ||
        (result & ~mask)) return false;
    *value = result;
    return true;
}
