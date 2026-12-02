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
    const uint32_t bar_masks[]={0xfff9,0xfffd,0xfff9,0xfffd,0xffe1,0xfffff000};
    for(unsigned i=0;i<6;i++){
        unsigned offset=0x10+4*i;uint32_t saved=rd(&pci,offset,4);
        assert(ahci_pci_config_write(&pci,offset,4,0xffffffff)==AHCI_PCI_OK);
        assert(rd(&pci,offset,4)==bar_masks[i]);
        assert(ahci_pci_config_write(&pci,offset,4,saved)==AHCI_PCI_OK);
        assert(rd(&pci,offset,4)==saved);
    }
    for(unsigned i=0;i<4;i++){
        unsigned offset=0x10+4*i;uint32_t mask=bar_masks[i]&~1u;
        assert(rd(&pci,offset,4)==1);
        assert(ahci_pci_config_write(&pci,offset,1,0xff)==AHCI_PCI_OK);
        assert(rd(&pci,offset,4)==((0xff&mask)|1));
        assert(ahci_pci_config_write(&pci,offset+1,1,0xc1)==AHCI_PCI_OK);
        assert(rd(&pci,offset,4)==((0xc1ff&mask)|1));
        assert(ahci_pci_config_write(&pci,offset+2,2,0xffff)==AHCI_PCI_OK);
        assert(rd(&pci,offset+2,2)==0);
        uint32_t saved=rd(&pci,offset,4);
        assert(ahci_pci_config_write(&pci,offset,1,0x100)==AHCI_PCI_UNSUPPORTED);
        assert(ahci_pci_config_write(&pci,offset+1,2,0)==AHCI_PCI_UNSUPPORTED);
        assert(rd(&pci,offset,4)==saved);
        assert(ahci_pci_config_read(&pci,offset+1,4).status==AHCI_PCI_UNSUPPORTED);
        assert(ahci_pci_config_write(&pci,offset,2,0xc101)==AHCI_PCI_OK);
        assert(rd(&pci,offset,4)==0xc101);
    }
    assert(ahci_pci_config_write(&pci,4,2,6)==AHCI_PCI_OK);
    assert(ahci_pci_mmio_write(&pci,1,0xd0000004,4,1)==AHCI_PCI_OK);
    for(unsigned i=0;i<4;i++)assert(rd(&pci,0x10+4*i,4)==0xc101);
    for(unsigned width=1;width<=4;width*=2)for(unsigned offset=0x30;offset<0x34;offset+=width){
        assert(rd(&pci,offset,width)==0);
        assert(ahci_pci_config_write(&pci,offset,width,width==4?UINT32_MAX:(1u<<(width*8))-1)==AHCI_PCI_OK);
        assert(rd(&pci,offset,width)==0);
    }
    assert(ahci_pci_config_write(&pci,0x30,1,0x100)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_read(&pci,0x31,4).status==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_read(&pci,0x2c,4).status==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_read(&pci,0xb3,1).status==AHCI_PCI_UNSUPPORTED);
    free(m.data);fclose(file);
    puts("AHCI six-BAR configuration probe/restore, legacy alignment and HR retention passed");return 0;
}
