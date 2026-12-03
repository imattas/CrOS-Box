#ifndef CROS_BOX_LINK_AHCI_PROFILE_H
#define CROS_BOX_LINK_AHCI_PROFILE_H

#include "ahci_pci.h"

/* Narrow Link board binding. The only board-specific PCI identity exposed by
 * this adapter is the published SATA function at 00:1f.2, 8086:1e03. Other
 * config-space fields remain owned by the generic AHCI model or unsupported;
 * this is not a complete Link PCH profile. */
#define LINK_AHCI_PCI_BDF UINT32_C(0x8000fa00)
#define LINK_AHCI_VENDOR_ID UINT16_C(0x8086)
#define LINK_AHCI_DEVICE_ID UINT16_C(0x1e03)

bool link_ahci_bdf_selected(uint32_t config_address);
struct ahci_pci_read link_ahci_config_read(struct ahci_pci *,unsigned offset,unsigned width);
enum ahci_pci_status link_ahci_config_write(struct ahci_pci *,unsigned offset,unsigned width,uint32_t value);

#endif
