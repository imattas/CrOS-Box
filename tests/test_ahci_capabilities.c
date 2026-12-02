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
static void run(bool vendor,unsigned first_width){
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
    assert(ahci_pci_bind_capabilities(&pci,vendor?0x1c00:0xc00));
    assert(!ahci_pci_bind_capabilities(&pci,0));
    const unsigned offsets[]={0x80,0x70,0xa8,0xb0};
    const unsigned ids[]={5,1,0x12,vendor?9:0x13};
    unsigned next=rd(&pci,0x34,1);
    for(unsigned i=0;i<4;i++){
        assert(next==offsets[i]);uint32_t header=rd(&pci,next,2);
        assert((header&255)==ids[i]);next=header>>8;
    }
    assert(next==0 && rd(&pci,0x70,4)==0x4003a801);
    assert(rd(&pci,0xa8,4)==0x0010b012 && rd(&pci,0xac,4)==0x48);
    assert(rd(&pci,0xb2,1)==6);
    /* xx06h never licenses fabricating the high byte. */
    assert(ahci_pci_config_read(&pci,0xb3,1).status==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_read(&pci,0xb2,2).status==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_read(&pci,0xb0,4).status==AHCI_PCI_UNSUPPORTED);
#define CFG(o,w,v) assert(ahci_pci_config_write(&pci,o,w,v)==AHCI_PCI_OK)
    CFG(0x70,4,0xffffffff);CFG(0xac,4,0xffffffff);CFG(0xb0,2,0xffff);CFG(0xb2,1,0xff);
    assert(rd(&pci,0x70,4)==0x4003a801 && rd(&pci,0xac,4)==0x48);
    assert(rd(&pci,0xb0,2)==ids[3] && rd(&pci,0xb2,1)==6);
    CFG(0xa8,1,0xff);assert(!pci.sata_next_written);
    struct ahci_pci untouched=pci;
    assert(ahci_pci_config_write(&pci,0xb2,2,0)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_write(&pci,0xa9,1,0x100)==AHCI_PCI_UNSUPPORTED);
    assert(!memcmp(&untouched,&pci,sizeof pci));
    unsigned next_value=first_width==4?0:0xb0;
    CFG(first_width==1?0xa9:0xa8,first_width,
        first_width==1?0xb0:first_width==2?0xb012:0xdead0012);
    uint32_t expected=0x00100012|(next_value<<8);
    assert(rd(&pci,0xa8,4)==expected && pci.sata_next_written);
    CFG(0xa9,1,next_value?0:0xb0);assert(rd(&pci,0xa8,4)==expected);
    CFG(4,2,6);
    assert(ahci_pci_mmio_write(&pci,1,0xd0000004,4,1)==AHCI_PCI_OK);
    assert(rd(&pci,0xa8,4)==expected && pci.sata_next_written);
    assert(rd(&pci,0x34,1)==0x80 && rd(&pci,0x70,4)==0x4003a801);
    assert(rd(&pci,0xac,4)==0x48 && rd(&pci,0xb0,2)==ids[3] && rd(&pci,0xb2,1)==6);
    CFG(0xa9,1,next_value?0:0xb0);assert(rd(&pci,0xa8,4)==expected);
    free(m.data);fclose(file);
#undef CFG
}
int main(void){for(unsigned w=1;w<=4;w*=2){run(false,w);run(true,w);}puts("PCI documented capability chain, write-once NEXT and unknown FLR stop passed");return 0;}
