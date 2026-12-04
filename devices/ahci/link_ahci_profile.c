#include "link_ahci_profile.h"

bool link_ahci_bdf_selected(uint32_t address){
    return (address&UINT32_C(0x80ffff00))==LINK_AHCI_PCI_BDF;
}

struct ahci_pci_read link_ahci_config_read(struct ahci_pci *pci,unsigned offset,unsigned width){
    if(!pci)return (struct ahci_pci_read){AHCI_PCI_INVALID,0};
    if((width==1 || width==2 || width==4) && !(offset&(width-1)) && offset<=4-width){
        uint32_t id=(uint32_t)LINK_AHCI_VENDOR_ID|((uint32_t)LINK_AHCI_DEVICE_ID<<16);
        return (struct ahci_pci_read){AHCI_PCI_OK,(id>>(offset*8))&
            (width==4?UINT32_MAX:(UINT32_C(1)<<(width*8))-1)};
    }
    /* Published Link board-status log records class 010601. Serve only reads
     * wholly inside bytes 09h..0bh. Byte 08h (RID) and crossing reads remain
     * explicit stops until the Link stepping is established. */
    if((width==1 || width==2) && !(offset&(width-1)) && offset>=9 && offset<=12-width){
        const uint8_t bytes[3]={LINK_AHCI_CLASS_PROG_IF,
                                LINK_AHCI_CLASS_SUBCLASS,
                                LINK_AHCI_CLASS_BASE};
        uint32_t value=0;
        for(unsigned i=0;i<width;i++)value|=(uint32_t)bytes[offset-9+i]<<(8*i);
        return (struct ahci_pci_read){AHCI_PCI_OK,value};
    }
    return ahci_pci_config_read(pci,offset,width);
}

enum ahci_pci_status link_ahci_config_write(struct ahci_pci *pci,unsigned offset,unsigned width,uint32_t value){
    if(!pci)return AHCI_PCI_INVALID;
    (void)value;
    if((width==1 || width==2 || width==4) && !(offset&(width-1)) && offset<=4-width)
        return AHCI_PCI_OK; /* PCI vendor/device ID fields are read-only. */
    if((width==1 || width==2) && !(offset&(width-1)) && offset>=9 && offset<=12-width)
        return AHCI_PCI_OK; /* PCI class code bytes are read-only. */
    return ahci_pci_config_write(pci,offset,width,value);
}
