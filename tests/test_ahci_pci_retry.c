#include "ahci_pci.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static bool reject_msi(void *context,uint32_t address,uint16_t data){
    (void)context;assert(address==0xfee00000 && data==0x40);return false;
}
static void run(bool enabled,bool fail_msi){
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
    assert(!ahci_pci_bind_retry(&pci,SATA_RETRY_MIN_TICKS));
    assert(ahci_pci_bind_pcs_handoff(&pci,1) && ahci_pci_bind_power(&pci));
    assert(!ahci_pci_bind_retry(&pci,SATA_RETRY_MIN_TICKS-1));
    assert(ahci_pci_bind_retry(&pci,SATA_RETRY_MIN_TICKS));
    assert(!ahci_pci_bind_retry(&pci,SATA_RETRY_MIN_TICKS));
    if(fail_msi)assert(ahci_pci_bind_msi(&pci,reject_msi,NULL));
#define CFG(o,w,v) assert(ahci_pci_config_write(&pci,o,w,v)==AHCI_PCI_OK)
#define MM(o,v) assert(ahci_pci_mmio_write(&pci,0,UINT64_C(0xd0000000)+(o),4,v)==AHCI_PCI_OK)
    CFG(0x93,1,0x80);assert(ahci_pci_config_read(&pci,0x92,2).value==0x8001);
    CFG(0x92,1,1);assert(ahci_pci_config_read(&pci,0x92,2).value==0x8001);
    CFG(0x93,1,0);assert(ahci_pci_config_read(&pci,0x92,2).value==1);
    if(enabled)CFG(0x92,2,0x8001);
    CFG(4,2,6);MM(0x100,0x400);MM(0x108,0x800);MM(0x12c,4);CFG(0x74,2,3);
    struct sata_phy before=phy;struct ata_device old=d;struct ahci_receive oldr=r;
    assert(ahci_pci_phy_step(&pci,0,3)==SATA_PHY_WAIT);
    assert(ahci_pci_oob_idle(&pci,0,h.phy_generation[0],phy.time+SATA_RETRY_MIN_TICKS)==SATA_PHY_WAIT);
    assert(!ahci_pci_retry_wait_begin(&pci,0,h.phy_generation[0],SATA_RETRY_COMINIT));
    assert(ahci_pci_phy_step(&pci,32,3)==SATA_PHY_REJECTED);
    assert(!memcmp(&before,&phy,sizeof phy) && !memcmp(&old,&d,sizeof d) && !memcmp(&oldr,&r,sizeof r));
    CFG(0x74,2,0);MM(0x12c,1);MM(0x12c,0);
    uint64_t generation=h.phy_generation[0],origin=phy.time;
    assert(ahci_pci_retry_wait_begin(&pci,0,generation,SATA_RETRY_COMINIT));
    assert(ahci_pci_config_write(&pci,0x93,1,enabled?0:0x80)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_read(&pci,0x92,2).value==(enabled?0x8001:1));
    CFG(4,2,0); /* Autonomous PHY/reset work does not depend on MSE/BME. */
    for(unsigned i=0;i<12;i++)assert(ahci_pci_phy_step(&pci,0,0)==SATA_PHY_PROGRESS);
    uint64_t until=origin+SATA_RETRY_MIN_TICKS;
    assert(ahci_pci_oob_idle(&pci,0,generation,until)==(enabled?SATA_PHY_RESTARTED:SATA_PHY_WAIT));
    assert(phy.time==until && h.phy_generation[0]==generation+(unsigned)enabled);
    assert(!d.available && !r.pending && !sata_phy_ready(&phy));
    assert(m.data[0x840]==0);CFG(4,2,6);
    if(enabled){
        if(fail_msi){
            CFG(0x84,4,0xfee00000);CFG(0x88,2,0x40);CFG(0x82,2,1);
            MM(0x114,0x40);MM(4,2);
            bool stopped=false;
            for(unsigned i=0;i<55;i++){
                enum sata_phy_result result=ahci_pci_phy_step(&pci,0,3);
                if(result==SATA_PHY_REJECTED){stopped=true;break;}
                assert(result==SATA_PHY_PROGRESS);
            }
            assert(stopped && ahci_pci_msi_failed(&pci));
            uint32_t state;assert(sata_phy_status(&phy,&state) && state==1);
            assert(ahci_pci_config_read(&pci,0x92,2).value==0x8101);
            before=phy;old=d;oldr=r;
            assert(ahci_pci_phy_step(&pci,0,3)==SATA_PHY_REJECTED);
            assert(ahci_pci_oob_idle(&pci,0,h.phy_generation[0],phy.time+SATA_RETRY_MIN_TICKS)==SATA_PHY_REJECTED);
            assert(!memcmp(&before,&phy,sizeof phy) && !memcmp(&old,&d,sizeof d) && !memcmp(&oldr,&r,sizeof r));
            free(m.data);fclose(file);return;
        }
        for(unsigned i=0;i<55;i++)assert(ahci_pci_phy_step(&pci,0,3)==
            (i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
        assert(ahci_pci_config_read(&pci,0x92,2).value==0x8101);
        assert(ahci_pci_reset_progress(&pci,0,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_DIAGNOSED);
        assert(ahci_pci_reset_progress(&pci,0,0,AHCI_RESET_INTERRUPT_CLEAR)==AHCI_RESET_DELIVERED);
        MM(0x118,0x10);assert(ahci_pci_receive(&pci,0)==AHCI_RECEIVE_PUBLISHED);
        assert(d.available && m.data[0x840]==0x34);
    }else{
        assert(ahci_pci_oob_idle(&pci,0,generation,until+SATA_RETRY_MIN_TICKS)==SATA_PHY_WAIT);
        assert(h.phy_generation[0]==generation && !d.available);
    }
    free(m.data);fclose(file);
#undef CFG
#undef MM
}
int main(void){run(false,false);run(true,false);run(true,true);puts("PCI PCS ORM controls timed retries; D3 gates clocks and reset work");return 0;}
