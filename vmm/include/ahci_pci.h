#ifndef CROS_BOX_AHCI_PCI_H
#define CROS_BOX_AHCI_PCI_H
#include "ahci_hba.h"
#include "pci_memory_bar.h"
/* Partial PCI adapter, not an enumeratable identity/profile or bus attachment.
 * Supports command MSE/BME/ID, RO-zero IOSE, and 32-bit non-prefetchable BAR5.
 * Status, identity, capabilities, other command features remain explicit stops.
 * Config supports byte/word command and byte/word/dword BAR accesses; MMIO
 * supports the HBA's DWORD subset. Bus owner handles collisions and no-decode.
 * Borrowed HBA and bindings stay serialized/stable. BME fall preflights all
 * engine stops before committing anything; unsupported drains stop atomically. */
struct ahci_pci { struct ahci_hba *hba;struct pci_memory_bar abar;uint16_t command; };
enum ahci_pci_status { AHCI_PCI_OK,AHCI_PCI_NO_DECODE,AHCI_PCI_UNSUPPORTED,AHCI_PCI_INVALID };
struct ahci_pci_read { enum ahci_pci_status status;uint32_t value; };
bool ahci_pci_init(struct ahci_pci *,struct ahci_hba *,uint64_t size,uint64_t base);
struct ahci_pci_read ahci_pci_config_read(struct ahci_pci *,unsigned offset,unsigned width);
enum ahci_pci_status ahci_pci_config_write(struct ahci_pci *,unsigned offset,unsigned width,uint32_t value);
struct ahci_pci_read ahci_pci_mmio_read(struct ahci_pci *,uint64_t address,unsigned width);
enum ahci_pci_status ahci_pci_mmio_write(struct ahci_pci *,uint32_t active_links,uint64_t address,unsigned width,uint32_t value);
struct ahci_issue_result ahci_pci_step(struct ahci_pci *,uint32_t active_links,unsigned port);
/* Scheduler receive publication derives BME from PCI command, independent
 * of MMIO MSE. The FIFO already owns the received FIS; no caller link mask or
 * manually supplied bus-master state is accepted. Does not create a response. */
enum ahci_receive_result ahci_pci_receive(struct ahci_pci *,unsigned port);
bool ahci_pci_interrupt(const struct ahci_pci *);
#endif
