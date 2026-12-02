#ifndef CROS_BOX_AMD_STONEY_PCI_H
#define CROS_BOX_AMD_STONEY_PCI_H
#include "../pci/pci_memory_bar.h"
#include "amd_stoney_nbio.h"
#include "amd_stoney_dce.h"
#include "amd_stoney_sdma.h"
#include "amd_stoney_ih.h"
#include "amd_stoney_sdma_ih_bridge.h"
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
    struct amd_ih_controller ih_controller;
    struct amd_stoney_sdma_ih_bridge ih_bridge;
    bool ih_bound;
    struct amd_stoney_smu smu;
    uint16_t command;
    uint16_t io_base;
    bool io_probe;
    uint32_t pcie_index;
    void *pcie_context;
    bool (*pcie_read)(void *, uint32_t, uint32_t *);
    bool (*pcie_write)(void *, uint32_t, uint32_t);
};

/* NBIO 6.1 SOC15 PCIe indirect window (BAR5, byte offsets). */
#define AMD_STONEY_PCIE_INDEX2 0x600U
#define AMD_STONEY_PCIE_DATA2  0x604U
typedef bool (*amd_stoney_pci_dma_read)(void *, uint64_t, void *, size_t);
typedef bool (*amd_stoney_pci_dma_write)(void *, uint64_t, const void *, size_t);
typedef bool (*amd_stoney_pci_pcie_read)(void *, uint32_t, uint32_t *);
typedef bool (*amd_stoney_pci_pcie_write)(void *, uint32_t, uint32_t);
bool amd_stoney_pci_init(struct amd_stoney_pci *);
/* Attach an owner-supplied NBIO PCIe-indirect register bank. Missing or
 * rejecting callbacks preserve the guest-visible unsupported operation. */
bool amd_stoney_pci_bind_pcie_backend(struct amd_stoney_pci *, void *,
                                      amd_stoney_pci_pcie_read,
                                      amd_stoney_pci_pcie_write);
/* Bind the source-backed Stoney SMU mailbox.  No default response is
 * synthesized; an owner must implement each message or indexed access. */
bool amd_stoney_pci_bind_smu(struct amd_stoney_pci *, void *,
                             amd_stoney_smu_notify);
bool amd_stoney_pci_bind_smu_index(struct amd_stoney_pci *, void *,
                                   amd_stoney_smu_index_read,
                                   amd_stoney_smu_index_write);
/* Bind the documented SDMA-v3 ring executor to an owner-supplied address
 * space.  No implicit RAM or interrupt backend is created. */
bool amd_stoney_pci_bind_dma(struct amd_stoney_pci *, void *,
                             amd_stoney_pci_dma_read,
                             amd_stoney_pci_dma_write);
/* Bind IH only from explicit owner-supplied ring geometry, event metadata and
 * delivery callback. No physical reset values or interrupt route are inferred. */
bool amd_stoney_pci_bind_ih(struct amd_stoney_pci *, uint64_t, uint32_t,
                            uint64_t, uint32_t, uint32_t,
                            const struct amd_ih_event *, uint8_t,
                            bool (*)(void *, uint64_t, const void *, size_t),
                            bool (*)(void *));
enum amd_ih_control_result amd_stoney_pci_configure_ih(struct amd_stoney_pci *,
                                                       bool, bool, bool, bool);
enum amd_sdma_status amd_stoney_pci_service_sdma(struct amd_stoney_pci *);
bool amd_stoney_pci_config_read(struct amd_stoney_pci *,unsigned,unsigned,uint32_t *);
bool amd_stoney_pci_config_write(struct amd_stoney_pci *,unsigned,unsigned,uint32_t);
bool amd_stoney_pci_mmio_contains(const struct amd_stoney_pci *,uint64_t,size_t);
bool amd_stoney_pci_mmio_read(const struct amd_stoney_pci *,uint64_t,unsigned,uint32_t *);
bool amd_stoney_pci_mmio_write(struct amd_stoney_pci *,uint64_t,unsigned,uint32_t);
#endif
