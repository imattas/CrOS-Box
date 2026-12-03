#ifndef CROS_BOX_PCI_CONFIG_MECH1_H
#define CROS_BOX_PCI_CONFIG_MECH1_H

#include <stdbool.h>
#include <stdint.h>

/* PCI configuration mechanism #1 port frontend. Device contents remain owned
 * by callbacks; an unknown bus/device/register is an explicit failure. */
struct pci_config_mech1 {
    uint32_t address;
    void *context;
    bool (*read)(void *, unsigned, unsigned, unsigned, unsigned, unsigned,
                 uint32_t *);
    bool (*write)(void *, unsigned, unsigned, unsigned, unsigned, unsigned,
                  uint32_t);
};

void pci_config_mech1_init(struct pci_config_mech1 *, void *,
        bool (*)(void *, unsigned, unsigned, unsigned, unsigned, unsigned,
                 uint32_t *),
        bool (*)(void *, unsigned, unsigned, unsigned, unsigned, unsigned,
                 uint32_t));
/* Clears only the CF8 selector; device configuration persists. */
void pci_config_mech1_reset(struct pci_config_mech1 *);
/* Handles one access at CF8 or CFC-CFF. `value` is input for writes and output
 * for reads. Failed accesses leave it and all model state unchanged. */
bool pci_config_mech1_io(struct pci_config_mech1 *, uint16_t port,
        unsigned width, bool write, uint32_t *value);

#endif
