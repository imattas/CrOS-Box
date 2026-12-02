#include "ahci_pci.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
struct sink { unsigned calls;uint32_t address;uint16_t data;bool reject; };
static bool deliver(void *context,uint32_t address,uint16_t data){
    struct sink *s=context;s->calls++;s->address=address;s->data=data;return !s->reject;
}
static int run(unsigned scenario){
    FILE *f=tmpfile();assert(f);uint8_t media[512];memset(media,0x2d,512);
    assert(fwrite(media,1,512,f)==512 && !fflush(f));
    struct disk_backend disk={fileno(f),512,false};struct ata_device d[2];
    struct guest_memory m={calloc(1,0x8000),0x8000};assert(m.data);
    struct ahci_receive rx[2]={{.slot=32,.tfd=0x40},{.slot=32,.tfd=0x40}};
    struct ahci_engine e[2]={0};struct ahci_interrupt irq={0};
    uint32_t *sources[32]={&rx[0].interrupt_status,&rx[1].interrupt_status};uint32_t masks[32]={0x7dc0007f,0x7dc0007f};
    assert(ahci_interrupt_init(&irq,3,sources,masks));
    struct ahci_port ports[2]={{&e[0],&irq,0},{&e[1],&irq,1}};
    struct ahci_port *bindings[32]={&ports[0],&ports[1]};
    for(unsigned i=0;i<2;i++){
        assert(ata_device_init(&d[i],&disk));
        assert(ata_device_control(&d[i],false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
        assert(ata_device_control(&d[i],false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
        assert(ata_device_run_diagnostics(&d[i],d[i].generation));
        assert(ata_device_accept_reset(&d[i],d[i].generation)); /* Ready fixture. */
        assert(ahci_engine_init(&e[i],&rx[i],&m,&d[i],1));
    }
    struct ahci_hba h={0};assert(ahci_hba_init(&h,&irq,bindings));
    struct ahci_pci pci={0};assert(!ahci_pci_init(&pci,&h,0x100,0xd0000000));
    assert(ahci_pci_init(&pci,&h,0x1000,0xd0000000));
    assert(!ahci_pci_init(&pci,&h,0x1000,0xd0000000));
    struct sata_phy phys[2]={0};struct sata_phy *phy_bindings[32]={&phys[0],&phys[1]};
    for(unsigned n=0;n<2;n++){
        assert(sata_phy_init(&phys[n],0));
        for(unsigned i=0;i<55;i++)assert(sata_phy_step(&phys[n],1,3)==(i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
    }
    assert(ahci_hba_bind_phys(&h,phy_bindings));
    struct sink sink={0};
    assert(ahci_pci_config_read(&pci,0x80,4).status==AHCI_PCI_UNSUPPORTED);
    assert(!ahci_pci_bind_msi(&pci,NULL,&sink));
    assert(ahci_pci_bind_msi(&pci,deliver,&sink));
    assert(!ahci_pci_bind_msi(&pci,deliver,&sink));
#define CFG(o,w,v) assert(ahci_pci_config_write(&pci,o,w,v)==AHCI_PCI_OK)
#define MM(o,v) assert(ahci_pci_mmio_write(&pci,3,UINT64_C(0xd0000000)+(o),4,v)==AHCI_PCI_OK)
    assert(ahci_pci_config_read(&pci,0x80,4).value==0x7005);
    CFG(0x80,2,0xffff);assert(ahci_pci_config_read(&pci,0x80,2).value==0x7005);
    CFG(0x82,2,0xfffe);assert(ahci_pci_config_read(&pci,0x82,2).value==0);
    CFG(0x84,4,0xfee00003);assert(ahci_pci_config_read(&pci,0x84,4).value==0xfee00000);
    CFG(0x85,1,0x20);assert(ahci_pci_config_read(&pci,0x84,4).value==0xfee02000);
    CFG(0x88,2,0x4040);CFG(0x89,1,0);assert(ahci_pci_config_read(&pci,0x88,2).value==0x40);
    assert(ahci_pci_config_read(&pci,0x88,4).status==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_write(&pci,0x85,2,0)==AHCI_PCI_UNSUPPORTED);
    CFG(4,2,0x406); /* Original setup disables INTx; MSI ignores CMD.ID. */
    CFG(0x82,2,1);
    assert(ahci_pci_config_write(&pci,0x84,4,0xfee03000)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_read(&pci,0x84,4).value==0xfee02000);
    MM(4,2);
    for(unsigned i=0;i<2;i++){
        unsigned p=0x100+i*0x80,clb=0x400+i*0x1000,fb=0x800+i*0x1000,table=0x3000+i*0x100;
        MM(p,clb);MM(p+8,fb);MM(p+0x14,1);MM(p+0x18,0x10);MM(p+0x18,0x11);
        put32(m.data+clb,5|(1u<<16));put32(m.data+clb+8,table);
        uint8_t *cf=m.data+table;cf[0]=0x27;cf[1]=0x80;cf[2]=0xc8;cf[7]=0x40;cf[12]=1;
        put32(cf+128,0x4000+i*512);put32(cf+140,511);MM(p+0x38,1);
        if(scenario==1 && i==1){
            sink.reject=true;
            assert(ahci_pci_step(&pci,3,i).status==AHCI_ISSUE_STOP);
            assert(ahci_pci_msi_failed(&pci) && sink.calls==2);
            assert(!rx[i].ci && !memcmp(m.data+0x4000+i*512,media,512));
            assert(ahci_pci_step(&pci,3,i).status==AHCI_ISSUE_STOP && sink.calls==2);
            free(m.data);fclose(f);return 0;
        }
        assert(ahci_pci_step(&pci,3,i).status==AHCI_ISSUE_COMPLETE);
        assert(!memcmp(m.data+0x4000+i*512,media,512));
        assert(sink.calls==i+1 && sink.address==0xfee02000 && sink.data==0x40);
        assert(!ahci_pci_interrupt(&pci));
    }
    CFG(4,2,6);assert(!ahci_pci_interrupt(&pci)); /* MSI excludes INTx independently of ID. */
    assert(ahci_pci_config_write(&pci,0x82,2,0)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_read(&pci,0x82,2).value==1);
    MM(4,0); /* Masking does not clear causes or PCI MSI enable. */
    assert(ahci_pci_mmio_write(&pci,3,0xd0000004,4,2)==AHCI_PCI_UNSUPPORTED);
    assert(!h.interrupt_enable && irq.status==3 && sink.calls==2);
    MM(0x110,1);MM(8,1);MM(0x190,1);MM(8,2);assert(!irq.status && sink.calls==2);
    MM(4,2);
    /* HR register phase preserves PCI configuration and observer binding. */
    MM(4,1);assert(h.reset_requested);assert(ahci_hba_reset_step(&h));
    assert(ahci_pci_config_read(&pci,0x82,2).value==1);
    assert(ahci_pci_config_read(&pci,0x84,4).value==0xfee02000);
    assert(ahci_pci_config_read(&pci,0x88,2).value==0x40);
    assert(!h.interrupt_enable && !irq.status);
    CFG(0x82,2,0);CFG(0x84,4,0xfee04000);CFG(0x82,2,1);
    MM(4,2);MM(0x114,1);
    if(scenario==2)CFG(4,2,2);
    unsigned expected_calls=scenario==2?2:3;
    sink.reject=true;rx[0].interrupt_status=1;
    assert(ahci_pci_mmio_write(&pci,3,0xd0000008,4,0)==AHCI_PCI_DELIVERY_FAILED);
    assert(ahci_pci_msi_failed(&pci) && sink.calls==expected_calls && irq.status==1);
    assert(ahci_pci_mmio_write(&pci,3,0xd0000008,4,1)==AHCI_PCI_DELIVERY_FAILED);
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_STOP && sink.calls==expected_calls);
    assert(ahci_pci_receive(&pci,0)==AHCI_RECEIVE_REJECTED);
    assert(ahci_pci_config_write(&pci,0x82,2,0)==AHCI_PCI_DELIVERY_FAILED);
    free(m.data);fclose(f);puts("AHCI PCI MSI: real read completion, configuration, masks, reset and delivery failure passed");return 0;
}

int main(void){return run(0)||run(1)||run(2);}
