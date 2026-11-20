#ifndef CROS_BOX_AHCI_HBA_H
#define CROS_BOX_AHCI_HBA_H
#include "ahci_port.h"
/* Internal AHCI-only global/register router, not a complete hardware profile.
 * CAP/VS/CAP2, HR, PHY and PCI attachment remain unsupported. GHC.AE is RO one
 * for this explicit subset; do not attach it as a legacy-capable HM75 profile.
 * Borrowed bindings are immutable and serialized. Sources synchronize IRQ
 * state after events; reads never advance devices or complete commands. */
struct ahci_hba { struct ahci_interrupt *irq;struct ahci_port *ports[32];bool interrupt_enable; };
struct ahci_hba_host { uint32_t active_links;bool bus_master,pci_interrupt_disabled; };
bool ahci_hba_init(struct ahci_hba *,struct ahci_interrupt *,struct ahci_port *const ports[32]);
/* Controller-reset register phase only (AHCI 1.3.1 10.4.3). Atomically resets
 * all modeled ports/IRQ state, preserving DMA bases and capability bindings.
 * Cancels host-owned work, not media effects already committed. ATA devices
 * are untouched: caller must separately implement COMRESET and link lifecycle.
 * GHC.HR writes remain unsupported until that complete path exists. */
bool ahci_hba_reset_registers(struct ahci_hba *);
/* Compose register reset and device-side COMRESET assertion atomically across
 * all attached ports. Captures both epochs and hands progress to each engine.
 * This is an internal owner entry, not GHC.HR completion: PHY/OOB signaling,
 * release timing and the diagnostic response's I policy remain external.
 * Cannot be used as standalone PxSCTL reset (different register reset domain). */
bool ahci_hba_comreset_begin(struct ahci_hba *);
struct ahci_port_read ahci_hba_read(struct ahci_hba *,uint32_t offset,unsigned width);
enum ahci_engine_status ahci_hba_write(struct ahci_hba *,const struct ahci_hba_host *,uint32_t offset,unsigned width,uint32_t value);
struct ahci_issue_result ahci_hba_step(struct ahci_hba *,const struct ahci_hba_host *,unsigned port);
bool ahci_hba_interrupt(const struct ahci_hba *,const struct ahci_hba_host *);
#endif
