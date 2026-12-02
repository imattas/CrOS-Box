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
    struct ahci_hba h={0};struct ahci_hba_host host={1,true,false};
    assert(ahci_hba_init_mode(&h,&irq,ports,false));
    assert(!ahci_hba_init_mode(&h,&irq,ports,false));
    struct sata_phy phy={0};assert(sata_phy_init(&phy,0));
    struct sata_phy *phys[32]={&phy};assert(ahci_hba_bind_phys(&h,phys));
    struct ahci_pci pci={0};unsigned messages=0;
    assert(ahci_pci_init(&pci,&h,0x1000,0xd0000000));
    assert(ahci_pci_bind_msi(&pci,message,&messages));
    assert(ahci_pci_config_write(&pci,4,2,6)==AHCI_PCI_OK);
    assert(ahci_pci_config_write(&pci,0x84,4,0xfee00000)==AHCI_PCI_OK);
    assert(ahci_pci_config_write(&pci,0x88,2,0x40)==AHCI_PCI_OK);
    assert(ahci_pci_config_write(&pci,0x82,2,1)==AHCI_PCI_UNSUPPORTED);
    assert(!pci.msi_enable);
#define WR(a,v) assert(ahci_pci_mmio_write(&pci,1,UINT64_C(0xd0000000)+(a),4,v)==AHCI_PCI_OK)
    assert(rd(&h,4)==0);
    assert(ahci_hba_read(&h,0,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_write(&h,&host,0x100,4,0x400)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_step(&h,&host,0).status==AHCI_ISSUE_WAIT);
    assert(ahci_hba_receive(&h,&host,0)==AHCI_RECEIVE_DEFERRED);
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_WAIT);
    assert(!ahci_hba_interrupt(&h,&host));
    assert(ahci_hba_write(&h,&host,4,2,0)==AHCI_ENGINE_UNSUPPORTED);
    WR(4,0x80000000);assert(rd(&h,4)==0x80000000);
    assert(ahci_pci_config_write(&pci,0x82,2,1)==AHCI_PCI_OK);
    struct ahci_hba msi_before=h;
    assert(ahci_pci_mmio_write(&pci,1,0xd0000004,4,0)==AHCI_PCI_UNSUPPORTED);
    assert(!memcmp(&msi_before,&h,sizeof h) && pci.msi_enable);
    assert((rd(&h,0)&0x40000)==0); /* Switchable, not AHCI-only. */
    WR(0x100,0x400);WR(0x108,0x800);WR(0x118,0x10);
    struct ahci_hba before=h;struct ahci_receive old_rx=rx;
    assert(ahci_hba_write(&h,&host,4,4,0)==AHCI_ENGINE_UNSUPPORTED);
    assert(!memcmp(&before,&h,sizeof h) && !memcmp(&old_rx,&rx,sizeof rx));
    WR(0x118,0);
    assert(ahci_pci_config_write(&pci,0x82,2,0)==AHCI_PCI_OK);
    WR(4,0);assert(rd(&h,4)==0); /* Quiescent disable with MSI off. */
    WR(4,0x80000002);assert(rd(&h,4)==0x80000002);
    assert(ahci_pci_config_write(&pci,0x82,2,1)==AHCI_PCI_OK);
    WR(0x114,1);rx.interrupt_status=1;ahci_interrupt_sync(&irq);
    assert(messages==1 && !ahci_pci_msi_failed(&pci));
    before=h;old_rx=rx;
    assert(ahci_pci_mmio_write(&pci,1,0xd0000004,4,0)==AHCI_PCI_UNSUPPORTED);
    assert(!memcmp(&before,&h,sizeof h) && !memcmp(&old_rx,&rx,sizeof rx));
    WR(0x110,1);WR(8,0xffffffff);
    WR(4,0x80000003);assert(rd(&h,4)==1); /* HR resets AE and IE. */
    assert(pci.msi_enable); /* HR leaves PCI configuration intact. */
    assert(rx.command_list==0x400 && rx.fis_base==0x800);
    before=h;
    assert(ahci_hba_write(&h,&host,4,4,0x80000000)==AHCI_ENGINE_UNSUPPORTED);
    assert(!memcmp(&before,&h,sizeof h));
    WR(4,0);assert(rd(&h,4)==1);assert(ahci_hba_reset_step(&h));
    assert(rd(&h,4)==0 && !ahci_hba_interrupt(&h,&host));
    /* PHY reset advances without AHCI software enabled; no receive DMA. */
    assert(ahci_hba_phy_step(&h,0,3)==SATA_PHY_PROGRESS);
    for(unsigned i=1;i<55;i++)assert(ahci_hba_phy_step(&h,0,3)==
        (i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
    assert(dev.phase==ATA_DEVICE_DIAGNOSTICS);
    assert(ahci_pci_receive(&pci,0)==AHCI_RECEIVE_DEFERRED);
    assert(ahci_pci_step(&pci,1,0).status==AHCI_ISSUE_WAIT);
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_WAIT);
    assert(messages==1 && !ahci_pci_msi_failed(&pci));
    WR(4,0x80000000);assert((rd(&h,0)&0x40000)==0);
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_DIAGNOSED);
    /* Fixed-AHCI default behavior remains a distinct choice. */
    struct ahci_hba fixed={0};assert(ahci_hba_init(&fixed,&irq,ports));
    assert(rd(&fixed,4)==0x80000000);
    free(mem.data);fclose(f);puts("AHCI switchable enable, reset and DMA gating passed");
    return 0;
}
