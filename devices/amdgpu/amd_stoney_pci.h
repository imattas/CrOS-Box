#ifndef CROS_BOX_AMD_STONEY_PCI_H
#define CROS_BOX_AMD_STONEY_PCI_H
#include "../pci/pci_memory_bar.h"
#include "amd_stoney_nbio.h"
#include "amd_stoney_dce.h"
#include "amd_stoney_sdma.h"
#include "amd_stoney_ih.h"
#include "amd_stoney_smu.h"
#include <stdbool.h>
#include <stdint.h>

/* Public lspci traces for Stoney 1002:98e4 establish these resource sizes:
 * BAR0=256 MiB prefetchable, BAR2=8 MiB prefetchable, BAR4=I/O 256 bytes,
 * BAR5=256 KiB non-prefetchable. This profile publishes PCI geometry only;
 * Stoney NBIO/MMIO and display state remain explicit unsupported operations. */
struct amd_stoney_pci {
    struct pci_memory_bar bars[6];
    struct amd_stoney_nbio nbio;
    struct amd_stoney_dce dce;
    struct amd_stoney_sdma sdma;
    struct amd_stoney_ih ih;
    struct amd_stoney_smu smu;
    uint16_t command;
    uint16_t io_base;
};
bool amd_stoney_pci_init(struct amd_stoney_pci *);
bool amd_stoney_pci_config_read(struct amd_stoney_pci *,unsigned,unsigned,uint32_t *);
bool amd_stoney_pci_config_write(struct amd_stoney_pci *,unsigned,unsigned,uint32_t);
bool amd_stoney_pci_mmio_contains(const struct amd_stoney_pci *,uint64_t,size_t);
bool amd_stoney_pci_mmio_read(const struct amd_stoney_pci *,uint64_t,unsigned,uint32_t *);
bool amd_stoney_pci_mmio_write(struct amd_stoney_pci *,uint64_t,unsigned,uint32_t);
#endif
