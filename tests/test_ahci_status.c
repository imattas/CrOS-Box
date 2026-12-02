#include "ahci_pci.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static bool sink(void *c,uint32_t a,uint16_t d){(void)c;(void)a;(void)d;return true;}
static uint32_t rd(struct ahci_pci *p,unsigned offset,unsigned width){
    struct ahci_pci_read r=ahci_pci_config_read(p,offset,width);assert(r.status==AHCI_PCI_OK);return r.value;
}
int main(void){
    FILE *file=tmpfile();assert(file);uint8_t media[512];memset(media,0x39,512);
    assert(fwrite(media,1,512,file)==512 && !fflush(file));
    struct disk_backend disk={fileno(file),512,true};struct ata_device d;
    assert(ata_device_init(&d,&disk) && ata_device_set_serial(&d,"CROSBOX-RESET-CHAIN"));
    struct guest_memory m={calloc(1,0x4000),0x4000};assert(m.data);
    struct ahci_receive r={.slot=32,.tfd=0x7f};struct ahci_engine engine={0};
    assert(ahci_engine_init(&engine,&r,&m,&d,1));
    uint32_t *sources[32]={&r.interrupt_status};uint32_t masks[32]={0x7dc0007f};struct ahci_interrupt irq={0};
    assert(ahci_interrupt_init(&irq,1,sources,masks));
    struct ahci_port port={&engine,&irq,0},*ports[32]={&port};struct ahci_hba h={0};
    assert(ahci_hba_init(&h,&irq,ports));struct sata_phy phy={0};assert(sata_phy_init(&phy,0));
    struct sata_phy *phys[32]={&phy};assert(ahci_hba_bind_phys(&h,phys));

    struct ahci_pci pci={0};assert(ahci_pci_init(&pci,&h,0x1000,0xd0000000));
    assert(!ahci_pci_bind_capabilities(&pci,0));
    assert(ahci_pci_bind_power(&pci) && ahci_pci_bind_wake(&pci));
    assert(ahci_pci_bind_io_window(&pci,0xc000));
    assert(!ahci_pci_bind_capabilities(&pci,0));
    assert(ahci_pci_bind_msi(&pci,sink,NULL));
    assert(ahci_pci_bind_capabilities(&pci,0xc00));
    assert(!ahci_pci_bind_capabilities(&pci,0));
    assert(rd(&pci,6,2)==0x02b0);
    assert(rd(&pci,4,4)==0x02b00000);
    assert(ahci_pci_report_error(&pci,AHCI_PCI_PARITY_ERROR));
    assert(ahci_pci_report_error(&pci,AHCI_PCI_MASTER_ABORT));
    assert(rd(&pci,6,2)==0xa2b0);
    assert(ahci_pci_config_write(&pci,6,1,0xff)==AHCI_PCI_OK);
    assert(rd(&pci,6,2)==0xa2b0); /* Low byte cannot clear high-byte errors. */
    assert(ahci_pci_config_write(&pci,7,1,0x80)==AHCI_PCI_OK);
    assert(rd(&pci,6,2)==0x22b0);
    assert(ahci_pci_config_write(&pci,7,1,0)==AHCI_PCI_OK);
    assert(rd(&pci,6,2)==0x22b0);
    assert(ahci_pci_config_write(&pci,4,4,0xffff0040)==AHCI_PCI_UNSUPPORTED);
    assert(rd(&pci,4,4)==0x22b00000); /* Failed command must not clear status. */
    assert(ahci_pci_config_write(&pci,4,4,0x20000006)==AHCI_PCI_OK);
    assert(rd(&pci,4,4)==0x02b00006);
    /* Synthetic in-flight engine state exercises the existing stop preflight. */
    struct ahci_engine saved_engine=engine;struct ahci_receive saved_receiver=r;
    engine.start=engine.command_running=engine.receive=engine.fis_running=true;r.pending=true;
    assert(ahci_pci_report_error(&pci,AHCI_PCI_MASTER_ABORT));
    struct ahci_engine busy_engine=engine;struct ahci_receive busy_receiver=r;
    assert(ahci_pci_config_write(&pci,4,4,0x20000002)==AHCI_PCI_UNSUPPORTED);
    assert(rd(&pci,4,4)==0x22b00006);
    assert(!memcmp(&engine,&busy_engine,sizeof engine) && !memcmp(&r,&busy_receiver,sizeof r));
    engine=saved_engine;r=saved_receiver;
    assert(ahci_pci_config_write(&pci,6,2,0x2000)==AHCI_PCI_OK);
    assert(ahci_interrupt_enable(&irq,0,1));
    assert(ahci_pci_mmio_write(&pci,1,0xd0000004,4,0x80000002)==AHCI_PCI_OK);
    r.interrupt_status=1;ahci_interrupt_sync(&irq);
    assert(ahci_pci_interrupt(&pci) && rd(&pci,6,2)==0x02b8);
    assert(ahci_pci_config_write(&pci,5,1,4)==AHCI_PCI_OK);
    assert(!ahci_pci_interrupt(&pci) && rd(&pci,6,2)==0x02b8);
    assert(ahci_pci_config_write(&pci,6,2,0xffff)==AHCI_PCI_OK);
    assert(rd(&pci,6,2)==0x02b8); /* RO interrupt status is not an ack. */
    assert(ahci_pci_report_error(&pci,AHCI_PCI_MASTER_ABORT));
    assert(ahci_pci_mmio_write(&pci,1,0xd0000110,4,1)==AHCI_PCI_OK);
    assert(ahci_pci_mmio_write(&pci,1,0xd0000008,4,1)==AHCI_PCI_OK);
    assert(!ahci_pci_report_error(&pci,(enum ahci_pci_error)99));
    assert(ahci_pci_config_write(&pci,7,1,0x100)==AHCI_PCI_UNSUPPORTED);
    assert(rd(&pci,6,2)==0x22b0);
    assert(ahci_pci_config_read(&pci,5,2).status==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_write(&pci,0x84,4,0xfee00000)==AHCI_PCI_OK);
    assert(ahci_pci_config_write(&pci,0x88,2,0x40)==AHCI_PCI_OK);
    assert(ahci_pci_config_write(&pci,0x82,2,1)==AHCI_PCI_OK);
    assert(ahci_interrupt_enable(&irq,0,1));
    assert(ahci_pci_mmio_write(&pci,1,0xd0000004,4,0x80000002)==AHCI_PCI_OK);
    r.interrupt_status=1;ahci_interrupt_sync(&irq);
    assert(!ahci_pci_msi_failed(&pci) && rd(&pci,6,2)==0x22b0);
    assert(ahci_pci_mmio_write(&pci,1,0xd0000110,4,1)==AHCI_PCI_OK);
    assert(ahci_pci_mmio_write(&pci,1,0xd0000008,4,1)==AHCI_PCI_OK);
    assert(ahci_pci_config_write(&pci,0x82,2,0)==AHCI_PCI_OK);
    assert(ahci_pci_mmio_write(&pci,1,0xd000012c,4,4)==AHCI_PCI_OK);
    assert(ahci_pci_config_write(&pci,0x74,1,3)==AHCI_PCI_OK);
    assert(!ahci_pci_report_error(&pci,AHCI_PCI_PARITY_ERROR));
    r.interrupt_status=1;ahci_interrupt_sync(&irq);
    assert(rd(&pci,6,2)==0x22b0);
    assert(ahci_pci_config_write(&pci,0x74,1,0)==AHCI_PCI_OK);
    assert(rd(&pci,6,2)==0x22b8);
    assert(ahci_pci_mmio_write(&pci,1,0xd0000004,4,1)==AHCI_PCI_OK);
    assert(rd(&pci,6,2)==0x22b0); /* HR clears IRQ, retains PCI errors. */
    free(m.data);fclose(file);
    puts("PCI Status W1C, interrupt-disable independence and command/status atomicity passed");return 0;
}
