#include "amd_stoney_pci.h"
#include <assert.h>
#include <stdio.h>
int main(void){struct amd_stoney_pci d;assert(amd_stoney_pci_init(&d));uint32_t v=0;
 assert(amd_stoney_pci_config_read(&d,0,4,&v)&&v==0x98e41002);
 assert(amd_stoney_pci_config_read(&d,0x10,4,&v)&&v==0xe000000c);
 assert(amd_stoney_pci_config_read(&d,0x18,4,&v)&&v==0xf000000c);
 assert(amd_stoney_pci_config_read(&d,0x20,4,&v)&&v==0x3001);
 assert(amd_stoney_pci_config_read(&d,0x24,4,&v)&&v==0xf0d00000);
 assert(amd_stoney_pci_config_write(&d,4,2,6));assert(amd_stoney_pci_mmio_contains(&d,0xe0000000,4096));
 assert(!amd_stoney_pci_mmio_read(&d,0xf0d00000+AMD_STONEY_SMC_RESPONSE,4,&v));
 assert(amd_stoney_pci_mmio_read(&d,0xf0000000+0x00c3*4,4,&v)&&v==512);
 assert(amd_stoney_pci_mmio_write(&d,0xf0000000+0x00ff*4,4,0xffffffff));
 assert(amd_stoney_pci_mmio_read(&d,0xf0000000+0x00ff*4,4,&v)&&v==3);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x1a00*4,4,1));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x1a00*4,4,&v)&&v==1);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x1c*4,4,3));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x1c*4,4,&v)&&v==3);
 assert(!amd_stoney_pci_mmio_write(&d,0xe0000000+0x1c*4,4,4));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x80*4,4,0x00040001));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x80*4,4,&v)&&v==0x00040001);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x83*4,4,0x12345678));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x83*4,4,&v)&&v==0x12345678);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x85*4,4,0x87654321));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x85*4,4,&v)&&v==0x87654321);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x81*4,4,0x00abc000));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x82*4,4,0x00000012));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x81*4,4,&v)&&v==0x00abc000);
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x82*4,4,&v)&&v==0x12);
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x88*4,4,0x00000034));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x89*4,4,0x00def000));
 assert(!amd_stoney_pci_mmio_write(&d,0xe0000000+0x89*4,4,1));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x8a*4,4,0x00000111));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x8a*4,4,&v)&&v==0x00000111);
 assert(!amd_stoney_pci_mmio_write(&d,0xe0000000+0x8a*4,4,0x80000000));
 assert(amd_stoney_pci_mmio_write(&d,0xe0000000+0x1a01*4,4,0x81234567));
 assert(amd_stoney_pci_mmio_read(&d,0xe0000000+0x1a01*4,4,&v)&&v==0x81234567);
 assert(!amd_stoney_pci_mmio_read(&d,0xf0000000+0x000f*4,4,&v));
 assert(!amd_stoney_pci_mmio_read(&d,0xe0000000,4,&v));
 assert(!amd_stoney_pci_mmio_contains(&d,0xe0000000,0x10000001));
 puts("Stoney PCI/NBIO identity, BAR geometry, documented MMIO and bounds passed");return 0;}
