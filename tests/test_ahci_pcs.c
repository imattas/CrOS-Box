#include "ahci_pci.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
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
    struct ahci_pci pci={0};
    assert(ahci_pci_init(&pci,&h,0x1000,0xd0000000));
    assert(ahci_pci_config_read(&pci,0x92,2).status==AHCI_PCI_UNSUPPORTED);
    assert(!ahci_pci_bind_pcs_handoff(&pci,3)); /* No unmodeled ports. */
    eng.start=true;assert(!ahci_pci_bind_pcs_handoff(&pci,1));eng.start=false;
    assert(!pci.pcs.initialized);
    assert(ahci_pci_bind_pcs_handoff(&pci,1));
    assert(!ahci_pci_bind_pcs_handoff(&pci,1));
#define CFG(o,w,v) assert(ahci_pci_config_write(&pci,o,w,v)==AHCI_PCI_OK)
#define PCS(v) do { struct ahci_pci_read result=ahci_pci_config_read(&pci,0x92,2); \
    assert(result.status==AHCI_PCI_OK && result.value==(v)); } while(0)
    PCS(1); /* Enabled by firmware policy, no device detection invented. */
    assert(!ahci_pci_pcs_observe(&pci,0,phy.handshake.generation+1));
    assert(!ahci_pci_pcs_observe(&pci,1,0));
    assert(ahci_pci_pcs_observe(&pci,0,phy.handshake.generation));PCS(1);
    struct sata_phy before_phy=phy;struct ata_device before_dev=dev;
    for(unsigned i=0;i<3;i++){PCS(1);CFG(0x92,2,0x7f01);}
    assert(!memcmp(&before_phy,&phy,sizeof phy) && !memcmp(&before_dev,&dev,sizeof dev));
    bool observed_cominit=false;
    for(unsigned i=0;i<55;i++){
        assert(sata_phy_step(&phy,phy.handshake.generation,3)==
            (i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
        uint32_t status;assert(sata_phy_status(&phy,&status));
        if((status&15)==1 && !observed_cominit){
            assert(!sata_phy_ready(&phy));PCS(1);
            assert(ahci_pci_pcs_observe(&pci,0,phy.handshake.generation));PCS(0x101);
            assert(!memcmp(&before_dev,&dev,sizeof dev));observed_cominit=true;
        }
    }
    assert(observed_cominit);PCS(0x101);
    assert(ahci_pci_pcs_observe(&pci,0,phy.handshake.generation));PCS(0x101);
    assert(ahci_pci_config_read(&pci,0x92,1).value==1);
    assert(ahci_pci_config_read(&pci,0x93,1).value==1);
    CFG(0x93,1,0);PCS(0x101); /* Presence is not writable or W1C. */
    CFG(0x92,1,0xff);PCS(0x101); /* Ineligible enables remain zero. */
    struct ahci_pci before=pci;
    assert(ahci_pci_config_write(&pci,0x92,2,0)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_write(&pci,0x93,1,0x80)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_write(&pci,0x92,1,0x101)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_write(&pci,0x92,4,1)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_read(&pci,0x93,2).status==AHCI_PCI_UNSUPPORTED);
    assert(!memcmp(&before,&pci,sizeof pci));
    /* AHCI mode changes and controller reset retain PCI PCS state. */
    CFG(4,2,6);
    assert(ahci_pci_mmio_write(&pci,1,0xd0000004,4,0x80000000)==AHCI_PCI_OK);
    assert(ahci_pci_mmio_write(&pci,1,0xd0000004,4,1)==AHCI_PCI_OK);
    PCS(0x101);
    assert(!ahci_pci_pcs_observe(&pci,0,before_phy.handshake.generation));
    assert(ahci_pci_pcs_observe(&pci,0,phy.handshake.generation));PCS(0x101);
    free(mem.data);fclose(f);
    puts("AHCI PCS handoff, observed presence, reset retention and explicit lifecycle stops passed");
    return 0;
}
