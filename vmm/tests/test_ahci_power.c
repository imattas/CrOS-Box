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
    assert(ahci_hba_init(&h,&irq,ports));
    struct sata_phy phy={0};assert(sata_phy_init(&phy,0));
    struct sata_phy *phys[32]={&phy};assert(ahci_hba_bind_phys(&h,phys));
    struct ahci_pci pci={0};unsigned messages=0;
    assert(ahci_pci_init(&pci,&h,0x1000,0xd0000000));
    assert(ahci_pci_config_read(&pci,0x74,2).status==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_bind_power(&pci));assert(!ahci_pci_bind_power(&pci));
    assert(ahci_pci_config_write(&pci,0x75,1,1)==AHCI_PCI_UNSUPPORTED);
    assert(!ahci_pci_wake_event(&pci)); /* No source contract bound. */
    assert(ahci_pci_bind_wake(&pci));assert(!ahci_pci_bind_wake(&pci));
    assert(!ahci_pci_wake_event(&pci)); /* Events only qualify in D3hot. */
    assert(ahci_pci_bind_msi(&pci,message,&messages));
#define CFG(o,w,v) assert(ahci_pci_config_write(&pci,o,w,v)==AHCI_PCI_OK)
#define WR(o,v) assert(ahci_pci_mmio_write(&pci,1,UINT64_C(0xd0000000)+(o),4,v)==AHCI_PCI_OK)
    assert(ahci_pci_config_read(&pci,0x74,2).value==8);
    CFG(4,2,6);CFG(0x84,4,0xfee00000);CFG(0x88,2,0x40);CFG(0x82,2,1);
    struct ahci_pci before=pci;struct ahci_hba old_h=h;
    assert(ahci_pci_config_write(&pci,0x74,2,3)==AHCI_PCI_UNSUPPORTED);
    assert(!memcmp(&before,&pci,sizeof pci) && !memcmp(&old_h,&h,sizeof h));
    WR(0x100,0x400);WR(0x108,0x800);WR(0x12c,4); /* Disabled PHY. */
    WR(0x114,1);WR(4,0x80000002);
    assert(rd(&h,0x128)==4);
    old_h=h;struct ahci_receive old_rx=rx;struct ata_device old_dev=dev;
    uint64_t generation=phy.handshake.generation;
    for(unsigned v=1;v<=2;v++)assert(ahci_pci_config_write(&pci,0x74,1,v)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_write(&pci,0x75,1,2)==AHCI_PCI_UNSUPPORTED); /* Reserved. */
    assert(ahci_pci_config_write(&pci,0x74,4,3)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_write(&pci,0x73,2,3)==AHCI_PCI_UNSUPPORTED);
    CFG(0x74,1,3);assert(ahci_pci_config_read(&pci,0x74,2).value==11);
    assert(ahci_pci_config_read(&pci,4,2).value==6);
    assert(ahci_pci_mmio_read(&pci,0xd0000004,4).status==AHCI_PCI_NO_DECODE);
    assert(ahci_pci_mmio_write(&pci,1,0xd0000004,4,1)==AHCI_PCI_NO_DECODE);
    assert(ahci_pci_step(&pci,1,0).status==AHCI_ISSUE_WAIT);
    assert(ahci_pci_receive(&pci,0)==AHCI_RECEIVE_DEFERRED);
    assert(ahci_pci_reset_progress(&pci,1,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_WAIT);
    assert(ahci_pci_step(&pci,1,32).status==AHCI_ISSUE_INVALID);
    assert(ahci_pci_receive(&pci,1)==AHCI_RECEIVE_REJECTED);
    assert(!ahci_pci_interrupt(&pci));
    assert(!memcmp(&old_h,&h,sizeof h) && !memcmp(&old_rx,&rx,sizeof rx));
    assert(!memcmp(&old_dev,&dev,sizeof dev) && phy.handshake.generation==generation);
    /* Latch an interrupt cause while powered down: no message until resume. */
    rx.interrupt_status=1;ahci_interrupt_sync(&irq);assert(messages==0);
    CFG(0x74,2,11);assert(messages==0); /* Repeated D3 writes are not resume. */
    CFG(0x74,2,8);assert(messages==1 && !ahci_pci_msi_failed(&pci));
    assert(ahci_pci_config_read(&pci,0x74,2).value==8);
    assert(rd(&h,4)==0x80000002 && rx.command_list==0x400 && rx.fis_base==0x800);
    assert(phy.handshake.generation==generation && pci.msi_enable);
    CFG(0x74,2,8);assert(messages==1); /* Repeated D0 must not resend. */
    CFG(0x74,2,3);assert(ahci_pci_wake_event(&pci));
    assert(ahci_pci_wake_event(&pci) && messages==1); /* Repeated input is a latch. */
    assert(ahci_pci_config_read(&pci,0x74,2).value==0x800b);
    assert(!ahci_pci_pme(&pci)); /* Masked wake still latches status. */
    CFG(0x75,1,1);assert(ahci_pci_pme(&pci));
    before=pci;
    assert(ahci_pci_config_write(&pci,0x75,1,0x82)==AHCI_PCI_UNSUPPORTED);
    assert(!memcmp(&before,&pci,sizeof pci)); /* Invalid write cannot W1C. */
    CFG(0x74,1,3);assert(ahci_pci_pme(&pci)); /* Low byte cannot W1C PMES. */
    CFG(0x75,1,0);assert(!ahci_pci_pme(&pci));
    assert(ahci_pci_config_read(&pci,0x74,2).value==0x800b);
    CFG(0x75,1,1);assert(ahci_pci_pme(&pci));
    CFG(0x74,1,0);assert(ahci_pci_pme(&pci)); /* D0 does not clear PME context. */
    assert(ahci_pci_config_read(&pci,0x74,2).value==0x8108);
    before=pci;assert(!ahci_pci_wake_event(&pci));assert(!memcmp(&before,&pci,sizeof pci));
    CFG(0x75,1,0x81);assert(!ahci_pci_pme(&pci));
    assert(ahci_pci_config_read(&pci,0x74,2).value==0x108);
    assert(messages==2); /* D0 delivered the preexisting AHCI IRQ, not PME. */
    CFG(0x75,1,0); /* Disable PME without changing power state. */
    WR(0x110,1);WR(8,0xffffffff);CFG(0x82,2,0);
    CFG(0x74,2,3);rx.interrupt_status=1;ahci_interrupt_sync(&irq);
    assert(!ahci_pci_interrupt(&pci));
    CFG(0x75,1,0x80); /* Clear an already-zero PMES; preserve D3. */
    assert(ahci_pci_config_read(&pci,0x74,1).value==11);
    CFG(0x74,1,0);assert(ahci_pci_interrupt(&pci)); /* INTx resume. */
    assert(ahci_pci_config_read(&pci,0x74,2).value==8); /* NSFRST stays one. */
    WR(0x110,1);WR(8,0xffffffff);CFG(0x82,2,1);CFG(0x74,2,3);
    CFG(4,2,2); /* Configuration remains accessible; disable bus mastering. */
    rx.interrupt_status=1;ahci_interrupt_sync(&irq);assert(messages==2);
    assert(ahci_pci_config_write(&pci,0x74,2,0)==AHCI_PCI_DELIVERY_FAILED);
    assert(ahci_pci_msi_failed(&pci) && !pci.d3hot && messages==2);
    assert(ahci_pci_config_read(&pci,0x74,2).value==8); /* Committed D0. */
    free(mem.data);fclose(f);puts("AHCI D3hot decode/DMA/interrupt gates and D0 context retention passed");
    return 0;
}
