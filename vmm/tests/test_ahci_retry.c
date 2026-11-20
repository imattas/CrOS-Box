#include "ahci_hba.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void run(unsigned failed_phase){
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

    struct ahci_hba_host host={0,true,false};
#define MM(o,v) assert(ahci_hba_write(&h,&host,o,4,v)==AHCI_ENGINE_OK)
    MM(0x100,0x400);MM(0x108,0x800);MM(0x12c,1);MM(0x12c,0);
    uint64_t generation=h.phy_generation[0],origin=phy.time;
    assert(ahci_hba_retry_wait_begin(&h,0,generation,SATA_RETRY_COMINIT));
    for(unsigned i=0;i<failed_phase*12;i++){
        assert(ahci_hba_phy_step(&h,0,3)==SATA_PHY_PROGRESS);
        if(i==35){
            origin=phy.time;assert(ahci_hba_retry_wait_begin(&h,0,generation,SATA_RETRY_COMWAKE));
        }
    }
    for(unsigned i=0;i<12;i++)assert(ahci_hba_phy_step(&h,0,0)==SATA_PHY_PROGRESS);
    if(failed_phase==2){origin=phy.time;assert(ahci_hba_retry_wait_begin(&h,0,generation,SATA_RETRY_COMWAKE));}
    uint64_t old_device=d.generation,old_receive=r.generation;
    uint64_t deadline=origin+SATA_RETRY_MIN_TICKS;
    assert(ahci_hba_idle_retry(&h,0,generation,deadline-1,SATA_RETRY_MIN_TICKS)==SATA_PHY_WAIT);
    assert(phy.time==deadline-1 && !sata_phy_ready(&phy));
    assert(d.generation==old_device && r.generation==old_receive);
    for(unsigned bad=0;bad<4;bad++){
        if(bad==3)r.pending=true;
        struct ahci_hba oldh=h;struct sata_phy oldphy=phy;struct ata_device oldd=d;
        struct ahci_engine olde=engine;struct ahci_receive oldr=r;
        enum sata_phy_result result=ahci_hba_idle_retry(&h,bad==0?1:0,
            generation+(bad==1),deadline,bad==2?SATA_RETRY_MIN_TICKS-1:SATA_RETRY_MIN_TICKS);
        assert(result==SATA_PHY_REJECTED || result==SATA_PHY_UNSUPPORTED);
        assert(!memcmp(&oldh,&h,sizeof h) && !memcmp(&oldphy,&phy,sizeof phy));
        assert(!memcmp(&oldd,&d,sizeof d) && !memcmp(&olde,&engine,sizeof engine));
        assert(!memcmp(&oldr,&r,sizeof r));r.pending=false;
    }
    /* A late receiver-token overflow must not commit even the idle clock. */
    r.generation=UINT64_MAX;engine.issue.generation=UINT64_MAX;engine.reset_receiver_generation=UINT64_MAX;
    struct sata_phy before_overflow=phy;struct ata_device before_device=d;
    assert(ahci_hba_idle_retry(&h,0,generation,deadline,SATA_RETRY_MIN_TICKS)==SATA_PHY_REJECTED);
    assert(!memcmp(&before_overflow,&phy,sizeof phy) && !memcmp(&before_device,&d,sizeof d));
    assert(r.generation==UINT64_MAX && engine.issue.generation==UINT64_MAX);
    r.generation=old_receive;engine.issue.generation=old_receive;engine.reset_receiver_generation=old_receive;
    phy.handshake.generation=UINT64_MAX;h.phy_generation[0]=UINT64_MAX;
    struct sata_phy max_phy=phy;struct ahci_receive before_receive=r;
    assert(ahci_hba_idle_retry(&h,0,UINT64_MAX,deadline,SATA_RETRY_MIN_TICKS)==SATA_PHY_REJECTED);
    assert(!memcmp(&max_phy,&phy,sizeof phy) && !memcmp(&before_device,&d,sizeof d));
    assert(!memcmp(&before_receive,&r,sizeof r));
    phy.handshake.generation=generation;h.phy_generation[0]=generation;
    assert(ahci_hba_idle_retry(&h,0,generation,deadline,SATA_RETRY_MIN_TICKS)==SATA_PHY_RESTARTED);
    assert(phy.time==deadline && h.phy_generation[0]==generation+1);
    assert(phy.handshake.generation==generation+1 && r.generation==old_receive+1);
    assert(d.generation==old_device+(failed_phase!=0));
    assert(d.phase==ATA_DEVICE_HARD_RESET_ASSERTED && !d.available);
    assert(engine.reset_pending && engine.reset_hardware && !engine.start);
    assert(engine.reset_receiver_generation==r.generation && engine.issue.generation==r.generation);
    assert(engine.reset_device_generation==d.generation && r.update_signature);
    assert(r.command_list==0x400 && r.fis_base==0x800 && (r.tfd&255)==0x7f);
    assert(!r.pending && !r.ci && h.sctl[0]==0);
    assert(phy.handshake.retry_wait==SATA_RETRY_COMINIT && phy.handshake.retry_since==deadline);
    assert(!ahci_hba_retry_wait_begin(&h,0,generation,SATA_RETRY_COMINIT));
    assert(ahci_hba_idle_retry(&h,0,generation,deadline,SATA_RETRY_MIN_TICKS)==SATA_PHY_REJECTED);
    if(failed_phase==0){
        /* Persistent loss triggers another real reset attempt, not success. */
        uint64_t retry_generation=h.phy_generation[0],receive_generation=r.generation;
        for(unsigned i=0;i<12;i++)assert(ahci_hba_phy_step(&h,0,0)==SATA_PHY_PROGRESS);
        assert(ahci_hba_idle_retry(&h,0,retry_generation,deadline+SATA_RETRY_MIN_TICKS,
            SATA_RETRY_MIN_TICKS)==SATA_PHY_RESTARTED);
        assert(h.phy_generation[0]==retry_generation+1 && r.generation==receive_generation+1);
        assert(!d.available && !r.pending && !sata_phy_ready(&phy));
    }
    for(unsigned i=0;i<55;i++)assert(ahci_hba_phy_step(&h,0,3)==
        (i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
    assert(!d.available && !r.pending);
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_DIAGNOSED);
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_CLEAR)==AHCI_RESET_DELIVERED);
    assert(d.available && r.pending); /* Explicit I=0 test fixture. */
    MM(0x118,0x10);
    assert(ahci_hba_receive(&h,&host,0)==AHCI_RECEIVE_PUBLISHED);
    assert(m.data[0x840]==0x34 && m.data[0x841]==0 && r.signature==0x101);
    free(m.data);fclose(file);
#undef MM
}
int main(void){
    for(unsigned phase=0;phase<4;phase++)run(phase);
    puts("AHCI timed OOB retry: atomic reset ownership, stale work and actual renegotiation passed");
    return 0;
}
