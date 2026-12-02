#ifndef CROS_BOX_AMD_STONEY_PCI_H
#define CROS_BOX_AMD_STONEY_PCI_H
#include "../pci/pci_memory_bar.h"
#include <stdbool.h>
#include <stdint.h>

/* Public lspci traces for Stoney 1002:98e4 establish these resource sizes:
 * BAR0=256 MiB prefetchable, BAR2=8 MiB prefetchable, BAR4=I/O 256 bytes,
 * BAR5=256 KiB non-prefetchable. This profile publishes PCI geometry only;
 * Stoney NBIO/MMIO and display state remain explicit unsupported operations. */
struct amd_stoney_pci {
    struct pci_memory_bar bars[6];
    uint16_t command;
    uint16_t io_base;
};
bool amd_stoney_pci_init(struct amd_stoney_pci *);
bool amd_stoney_pci_config_read(struct amd_stoney_pci *,unsigned,unsigned,uint32_t *);
bool amd_stoney_pci_config_write(struct amd_stoney_pci *,unsigned,unsigned,uint32_t);
bool amd_stoney_pci_mmio_contains(const struct amd_stoney_pci *,uint64_t,size_t);
#endif
