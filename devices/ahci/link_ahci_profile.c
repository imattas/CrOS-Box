#include "link_ahci_profile.h"

bool link_ahci_bdf_selected(uint32_t address){
    return (address&UINT32_C(0x80ffff00))==LINK_AHCI_PCI_BDF;
}

struct ahci_pci_read link_ahci_config_read(struct ahci_pci *pci,unsigned offset,unsigned width){
    if(!pci)return (struct ahci_pci_read){AHCI_PCI_INVALID,0};
    if((width==1 || width==2 || width==4) && !(offset&(width-1)) && offset+width<=4){
        uint32_t id=(uint32_t)LINK_AHCI_VENDOR_ID|((uint32_t)LINK_AHCI_DEVICE_ID<<16);
        return (struct ahci_pci_read){AHCI_PCI_OK,(id>>(offset*8))&
            (width==4?UINT32_MAX:(UINT32_C(1)<<(width*8))-1)};
    }
    return ahci_pci_config_read(pci,offset,width);
}

enum ahci_pci_status link_ahci_config_write(struct ahci_pci *pci,unsigned offset,unsigned width,uint32_t value){
    if(!pci)return AHCI_PCI_INVALID;
    (void)value;
    if((width==1 || width==2 || width==4) && !(offset&(width-1)) && offset+width<=4)
        return AHCI_PCI_OK; /* PCI vendor/device ID fields are read-only. */
    return ahci_pci_config_write(pci,offset,width,value);
}
