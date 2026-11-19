#ifndef CROS_BOX_AHCI_PORT_H
#define CROS_BOX_AHCI_PORT_H
#include "ahci_engine.h"
#include "ahci_interrupt.h"
/* Internal partial port-register adapter. Offsets are port-relative, DWORD
 * accesses only. Not a complete HBA/profile: PHY/reset/PCI remain external.
 * Borrowed engine and IRQ binding remain stable and serialized. External
 * source events must synchronize the interrupt owner before guest observation.
 * Unsupported returns must stop execution, never be converted to read zero.
 * Reads do not process commands. The scheduler explicitly calls step/receive. */
struct ahci_port { struct ahci_engine *engine;struct ahci_interrupt *irq;unsigned index; };
struct ahci_port_read { enum ahci_engine_status status;uint32_t value; };
struct ahci_port_read ahci_port_read(struct ahci_port *,uint32_t offset,unsigned width);
enum ahci_engine_status ahci_port_write(struct ahci_port *,const struct ahci_engine_host *,uint32_t offset,unsigned width,uint32_t value);
struct ahci_issue_result ahci_port_step(struct ahci_port *,const struct ahci_engine_host *);
enum ahci_receive_result ahci_port_receive(struct ahci_port *,const struct ahci_engine_host *);
#endif
