#ifndef CROS_BOX_LINK_AHCI_PROFILE_H
#define CROS_BOX_LINK_AHCI_PROFILE_H

#include "ahci_pci.h"

/* Narrow Link board binding. Exposes the published SATA function identity and
 * class-code bytes at 00:1f.2. The revision byte and any access containing it
 * remain unsupported until the Link stepping is established. */
#define LINK_AHCI_PCI_BDF UINT32_C(0x8000fa00)
#define LINK_AHCI_VENDOR_ID UINT16_C(0x8086)
#define LINK_AHCI_DEVICE_ID UINT16_C(0x1e03)
#define LINK_AHCI_CLASS_PROG_IF UINT8_C(0x01)
#define LINK_AHCI_CLASS_SUBCLASS UINT8_C(0x06)
#define LINK_AHCI_CLASS_BASE UINT8_C(0x01)

bool link_ahci_bdf_selected(uint32_t config_address);
struct ahci_pci_read link_ahci_config_read(struct ahci_pci *,unsigned offset,unsigned width);
enum ahci_pci_status link_ahci_config_write(struct ahci_pci *,unsigned offset,unsigned width,uint32_t value);

#endif
