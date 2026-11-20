#include "ahci_pci.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static uint32_t rd(struct ahci_hba *h,unsigned a){
    struct ahci_port_read r=ahci_hba_read(h,a,4);assert(r.status==AHCI_ENGINE_OK);return r.value;
}
static bool message(void *context,uint32_t address,uint16_t data){
    assert(address==0xfee00000 && data==0x40);++*(unsigned *)context;return true;
}
int main(void){
    FILE *f=tmpfile();assert(f);uint8_t media[512]={0};
    assert(fwrite(media,1,sizeof media,f)==sizeof media && !fflush(f));
    struct disk_backend disk={fileno(f),512,false};struct ata_device dev;
    assert(ata_device_init(&dev,&disk));
    struct guest_memory mem={calloc(1,0x8000),0x8000};assert(mem.data);
    struct ahci_receive rx={.generation=1,.slot=32,.tfd=0x40};
    struct ahci_engine eng={0};assert(ahci_engine_init(&eng,&rx,&mem,&dev,1));
    uint32_t *sources[32]={&rx.interrupt_status},masks[32]={0x7dc0007f};
    struct ahci_interrupt irq={0};assert(ahci_interrupt_init(&irq,1,sources,masks));
    struct ahci_port p={&eng,&irq,0};struct ahci_port *ports[32]={&p};
    struct ahci_hba h={0};
    assert(ahci_hba_init_mode(&h,&irq,ports,false));
    struct sata_phy phy={0};assert(sata_phy_init(&phy,0));
    struct sata_phy *phys[32]={&phy};assert(ahci_hba_bind_phys(&h,phys));
    struct ahci_pci pci={0};unsigned messages=0;
    assert(ahci_pci_init(&pci,&h,0x1000,0xd0000000));
    assert(ahci_pci_bind_power(&pci));
    assert(!ahci_pci_bind_io_window(&pci,0xc001));
    assert(ahci_pci_bind_io_window(&pci,0xc000));
    assert(!ahci_pci_bind_io_window(&pci,0xc000));
    assert(ahci_pci_bind_msi(&pci,message,&messages));
#define CFG(o,w,v) assert(ahci_pci_config_write(&pci,o,w,v)==AHCI_PCI_OK)
#define OUT(o,v) assert(ahci_pci_io_write(&pci,1,0xc000+(o),4,v)==AHCI_PCI_OK)
    assert(ahci_pci_config_read(&pci,0x20,4).value==0xc001);
    assert(ahci_pci_io_read(&pci,0xc010,4).status==AHCI_PCI_NO_DECODE);
    CFG(0x20,4,0xffffffff);assert(ahci_pci_config_read(&pci,0x20,4).value==0xffe1);
    CFG(0x20,4,0xc01f);assert(ahci_pci_config_read(&pci,0x20,4).value==0xc001);
    CFG(4,2,1); /* IOSE only: index/data does not depend on MSE. */
    assert(ahci_pci_mmio_read(&pci,0xd0000004,4).status==AHCI_PCI_NO_DECODE);
    assert(ahci_pci_io_read(&pci,0xbffc,4).status==AHCI_PCI_NO_DECODE);
    assert(ahci_pci_io_read(&pci,0xc020,4).status==AHCI_PCI_NO_DECODE);
    assert(ahci_pci_io_read(&pci,0xc000,4).status==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_io_read(&pci,0xc010,2).status==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_io_read(&pci,0xc010,4).value==0);
    OUT(0x10,7);assert(ahci_pci_io_read(&pci,0xc010,4).value==4);
    OUT(0x14,0x80000000);assert(rd(&h,4)==0x80000000);
    CFG(4,2,7);CFG(0x84,4,0xfee00000);CFG(0x88,2,0x40);CFG(0x82,2,1);
    struct ahci_hba old=h;
    assert(ahci_pci_io_write(&pci,1,0xc014,4,0)==AHCI_PCI_UNSUPPORTED);
    assert(!memcmp(&old,&h,sizeof h)); /* Same MSI/AE guard as BAR MMIO. */
    OUT(0x10,0x100);OUT(0x14,0x400);
    assert(ahci_pci_mmio_read(&pci,0xd0000100,4).value==0x400);
    assert(ahci_pci_mmio_write(&pci,1,0xd0000100,4,0x800)==AHCI_PCI_OK);
    assert(ahci_pci_io_read(&pci,0xc014,4).value==0x800); /* One backing state. */
    OUT(0x10,0x7fc);assert(ahci_pci_io_read(&pci,0xc014,4).status==AHCI_PCI_UNSUPPORTED);
    OUT(0x10,0x12c);OUT(0x14,4);CFG(0x74,2,3);
    assert(ahci_pci_io_read(&pci,0xc010,4).status==AHCI_PCI_NO_DECODE);
    assert(ahci_pci_io_write(&pci,1,0xc010,4,4)==AHCI_PCI_NO_DECODE);
    CFG(0x74,2,0);assert(ahci_pci_io_read(&pci,0xc010,4).value==0x12c);
    CFG(4,2,6);assert(ahci_pci_io_read(&pci,0xc010,4).status==AHCI_PCI_NO_DECODE);
    CFG(0x20,2,0xffe0);CFG(4,2,7);
    assert(ahci_pci_io_read(&pci,0xc010,4).status==AHCI_PCI_NO_DECODE);
    assert(ahci_pci_io_read(&pci,0xfff0,4).value==0x12c);
    assert(ahci_pci_io_read(&pci,0xffff,4).status==AHCI_PCI_NO_DECODE);
    free(mem.data);fclose(f);puts("AHCI indexed I/O shared state, BAR decode, MSI and power gating passed");
    return 0;
}
