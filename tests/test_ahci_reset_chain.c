#include "ahci_pci.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static unsigned word(const uint8_t *p,unsigned n){return p[n*2]|((unsigned)p[n*2+1]<<8);}
static void command(struct guest_memory *m,uint8_t op,bool control,bool asserted){
    memset(m->data+0x400,0,32);memset(m->data+0x1000,0,144);
    put32(m->data+0x400,5|(control?(asserted?0x500:0):(1u<<16)));
    put32(m->data+0x408,0x1000);
    uint8_t *f=m->data+0x1000;f[0]=0x27;f[1]=control?0:0x80;f[2]=op;
    f[7]=control?0:0x40;f[12]=control?0:1;f[15]=asserted?4:0;
    if(!control){put32(f+128,0x2000);put32(f+140,511);}
}
static void run(bool hard_i,bool soft_i,bool srst_offline){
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
    assert(ahci_pci_config_write(&pci,4,2,6)==AHCI_PCI_OK);
    struct ahci_hba_host host={0,true,false};
#define MM(o,v) assert(ahci_pci_mmio_write(&pci,0,UINT64_C(0xd0000000)+(o),4,v)==AHCI_PCI_OK)
    MM(0x100,0x400);MM(0x108,0x800);MM(0x118,0x10);MM(0x114,1);MM(4,2);
    /* Original speed-change prefix: offline, then program speed/COMRESET.
     * No ATA state or diagnostic result may be manufactured by going offline. */
    struct ata_device offline_device=d;uint64_t offline_epoch=r.generation;
    MM(0x12c,0x304);
    assert(ahci_pci_mmio_read(&pci,0xd0000128,4).value==4);
    assert(r.generation==offline_epoch+1 && !memcmp(&offline_device,&d,sizeof d));
    assert(ahci_hba_phy_step(&h,0,3)==SATA_PHY_WAIT);
    assert(ahci_pci_step(&pci,0,0).status==AHCI_ISSUE_WAIT);
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_IDLE);
    struct sata_phy offline_phy=phy;struct ahci_receive offline_rx=r;
    MM(0x12c,0x314); /* Same offline state with a Gen1 ceiling. */
    assert(!memcmp(&offline_phy,&phy,sizeof phy) && !memcmp(&offline_rx,&r,sizeof r));
    assert(ahci_pci_mmio_write(&pci,0,0xd000012c,4,0x310)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_mmio_read(&pci,0xd000012c,4).value==0x314);
    /* Original hardreset's default-speed SControl sequence, with real clocked
     * COMRESET. The host fixture, not original driver instructions, issues it. */
    MM(0x12c,0x311);
    for(unsigned i=0;i<4704;i++)assert(ahci_hba_phy_step(&h,0,3)==SATA_PHY_PROGRESS);
    assert(phy.time>=3000000 && !d.available);
    MM(0x12c,0x310);
    for(unsigned i=0;i<55;i++)assert(ahci_hba_phy_step(&h,0,3)==(i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
    MM(0x130,UINT32_MAX);MM(0x110,UINT32_MAX);MM(8,1);
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_DIAGNOSED);
    struct ata_device pending=d;struct ahci_receive pending_r=r;
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_NEEDS_INTERRUPT);
    assert(!memcmp(&pending,&d,sizeof d) && !memcmp(&pending_r,&r,sizeof r));
    /* Both I values are explicit transport fixtures, never an endpoint policy. */
    assert(ahci_hba_reset_progress(&h,&host,0,hard_i?AHCI_RESET_INTERRUPT_ASSERTED:AHCI_RESET_INTERRUPT_CLEAR)==AHCI_RESET_DELIVERED);
    assert(r.pending && d.available && r.fis[1]==(hard_i?0x40:0));
    assert(ahci_pci_config_write(&pci,4,2,2)==AHCI_PCI_OK);
    assert(ahci_pci_receive(&pci,0)==AHCI_RECEIVE_DEFERRED && m.data[0x840]==0);
    assert(ahci_pci_mmio_write(&pci,0,0xd0000118,4,0x11)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_write(&pci,4,2,6)==AHCI_PCI_OK);
    /* FRE gates reception; MSE gates MMIO decoding, not already-owned DMA. */
    MM(0x118,0);assert(ahci_pci_receive(&pci,0)==AHCI_RECEIVE_DEFERRED && r.pending);
    MM(0x118,0x10);
    struct ahci_receive before_invalid=r;
    assert(ahci_pci_receive(&pci,1)==AHCI_RECEIVE_REJECTED);
    assert(ahci_pci_receive(&pci,32)==AHCI_RECEIVE_REJECTED);
    assert(ahci_pci_receive(NULL,0)==AHCI_RECEIVE_REJECTED);
    assert(!memcmp(&before_invalid,&r,sizeof r));
    assert(ahci_pci_config_write(&pci,4,2,4)==AHCI_PCI_OK);
    assert(ahci_pci_mmio_read(&pci,0xd0000120,4).status==AHCI_PCI_NO_DECODE);
    assert(ahci_pci_receive(&pci,0)==AHCI_RECEIVE_PUBLISHED);
    assert(ahci_pci_receive(&pci,0)==AHCI_RECEIVE_IGNORED);
    assert(ahci_pci_config_write(&pci,4,2,6)==AHCI_PCI_OK);
    assert(r.signature==0x101 && r.tfd==0x140 && !r.ci && !r.interrupt_status);
    assert(m.data[0x840]==0x34 && m.data[0x841]==(hard_i?0x40:0));
    MM(0x118,0x11); /* Readiness and DMA publication precede engine restart. */
    /* ahci_hardreset's online -EAGAIN leads to these SRST control FISes.
     * Only sequencing is replayed here, not the driver's intervening sleep. */
    command(&m,0,true,true);MM(0x138,1);
    assert(ahci_pci_step(&pci,0,0).status==AHCI_ISSUE_CONTROL_TRANSMITTED);
    assert(d.phase==ATA_DEVICE_RESET_ASSERTED && !d.available && !r.ci && !(r.tfd&0x80));
    if(srst_offline){
        MM(0x118,0x10); /* Separate stopped-SRST rejection trajectory. */
        struct ata_device asserted_device=d;struct ahci_receive asserted_rx=r;
        struct sata_phy asserted_phy=phy;
        assert(ahci_pci_mmio_write(&pci,0,0xd000012c,4,0x314)==AHCI_PCI_UNSUPPORTED);
        assert(!memcmp(&asserted_device,&d,sizeof d) && !memcmp(&asserted_rx,&r,sizeof r));
        assert(!memcmp(&asserted_phy,&phy,sizeof phy));
        free(m.data);fclose(file);return;
    }
    uint64_t srst_epoch=d.generation;
    command(&m,0,true,false);MM(0x138,1);
    assert(ahci_pci_step(&pci,0,0).status==AHCI_ISSUE_CONTROL_TRANSMITTED);
    assert(d.phase==ATA_DEVICE_DIAGNOSTICS && d.generation==srst_epoch && r.ci==1 && (r.tfd&0x80));
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_DIAGNOSED);
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_NEEDS_INTERRUPT);
    assert(r.ci==1 && !d.available);
    assert(ahci_hba_reset_progress(&h,&host,0,soft_i?AHCI_RESET_INTERRUPT_ASSERTED:AHCI_RESET_INTERRUPT_CLEAR)==AHCI_RESET_DELIVERED);
    assert(r.ci==1 && r.pending);
    assert(ahci_pci_receive(&pci,0)==AHCI_RECEIVE_PUBLISHED);
    assert(!r.ci && r.tfd==0x140 && r.signature==0x101 && r.interrupt_status==(soft_i?1u:0u));
    assert(ahci_pci_interrupt(&pci)==soft_i);
    MM(0x110,UINT32_MAX);MM(8,1);assert(!ahci_pci_interrupt(&pci));
    command(&m,0xec,false,false);MM(0x138,1);
    assert(ahci_pci_step(&pci,0,0).status==AHCI_ISSUE_COMPLETE);
    assert(word(m.data+0x2000,60)==1 && word(m.data+0x2000,88)==0x3f);
    assert(m.data[0x2014]=='R' && m.data[0x2015]=='C');
    command(&m,0x25,false,false);memset(m.data+0x2000,0,512);MM(0x138,1);
    assert(ahci_pci_step(&pci,0,0).status==AHCI_ISSUE_COMPLETE);
    assert(!memcmp(media,m.data+0x2000,512) && !r.ci && r.transferred==512);
    uint8_t actual[512];assert(disk_backend_read(&disk,0,actual,512) && !memcmp(actual,media,512));
    MM(4,1);uint64_t hr_generation=r.generation;
    assert(ahci_pci_receive(&pci,0)==AHCI_RECEIVE_DEFERRED && r.generation==hr_generation);
    assert(ahci_hba_reset_step(&h));
    assert(ahci_pci_receive(&pci,0)==AHCI_RECEIVE_IGNORED);
    free(m.data);fclose(file);
#undef MM
}
int main(void){
    for(unsigned hi=0;hi<2;hi++)for(unsigned si=0;si<2;si++){
        run(hi!=0,si!=0,false);run(hi!=0,si!=0,true);
    }
    puts("AHCI reset chain: COMRESET, explicit I fixtures, SRST, IDENTIFY and actual read passed");
    return 0;
}
