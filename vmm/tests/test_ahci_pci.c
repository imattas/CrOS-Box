#include "ahci_pci.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
int main(void){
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
#define CFG(o,w,v) assert(ahci_pci_config_write(&pci,o,w,v)==AHCI_PCI_OK)
#define MM(a,v) assert(ahci_pci_mmio_write(&pci,3,UINT64_C(0xd1000000)+(a),4,v)==AHCI_PCI_OK)
    assert(ahci_pci_mmio_read(&pci,0xd0000004,4).status==AHCI_PCI_NO_DECODE);
    CFG(0x24,4,0xffffffff);assert(ahci_pci_config_read(&pci,0x24,4).value==0xfffff000);
    CFG(0x24,4,0xd100000f);assert(ahci_pci_config_read(&pci,0x24,4).value==0xd1000000);
    CFG(4,1,3);assert(ahci_pci_config_read(&pci,4,2).value==2); /* IOSE RO zero. */
    assert(ahci_pci_mmio_read(&pci,0xd0000004,4).status==AHCI_PCI_NO_DECODE);
    assert(ahci_pci_mmio_read(&pci,0xd1000004,4).value==0x80000000);
    assert(ahci_pci_mmio_read(&pci,0xd1001000,4).status==AHCI_PCI_NO_DECODE);
    assert(ahci_pci_mmio_read(&pci,UINT64_MAX,4).status==AHCI_PCI_NO_DECODE);
    assert(ahci_pci_mmio_read(&pci,0xd1000000,4).status==AHCI_PCI_UNSUPPORTED);
    /* Pre-negotiated PHY handoff fixture; the ATA readiness fixture above is
     * separate. The PCI adapter exposes the bound model's real capability. */
    struct sata_phy phys[2]={0};struct sata_phy *phy_bindings[32]={&phys[0],&phys[1]};
    for(unsigned n=0;n<2;n++){
        assert(sata_phy_init(&phys[n],0));
        for(unsigned i=0;i<55;i++)assert(sata_phy_step(&phys[n],1,3)==
            (i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
    }
    assert(ahci_hba_bind_phys(&h,phy_bindings));
    /* Pinned libahci ahci_save_initial_config read order and CAP2 gate.
     * Source replay only: these instructions are not the original kernel. */
    uint32_t initial_cap=ahci_pci_mmio_read(&pci,0xd1000000,4).value;
    uint32_t initial_pi=ahci_pci_mmio_read(&pci,0xd100000c,4).value;
    struct ahci_pci_read version=ahci_pci_mmio_read(&pci,0xd1000010,4);
    assert(version.status==AHCI_PCI_OK && version.value==0x10301);
    assert((version.value>>16)>1 || ((version.value>>16)==1 && (version.value&0xffff)>=0x200));
    struct ahci_pci_read cap2=ahci_pci_mmio_read(&pci,0xd1000024,4);
    assert(cap2.status==AHCI_PCI_OK && cap2.value==0);
    assert(initial_cap==0x148001 && initial_pi==3);
    MM(0x10,0);MM(0x24,0xffffffff);
    assert(ahci_pci_mmio_read(&pci,0xd1000010,4).value==version.value);
    assert(ahci_pci_mmio_read(&pci,0xd1000024,4).value==cap2.value);

    assert(ahci_pci_mmio_read(&pci,0xd1000000,4).value==0x148001);
    assert(ahci_pci_mmio_read(&pci,0xd1000128,4).value==0x113);
    assert(ahci_pci_mmio_read(&pci,0xd10001a8,4).value==0x113);
    /* Replay the pinned original driver's ahci_power_up expression through
     * BAR MMIO. Active is already negotiated; do not alter PHY or device. */
    struct sata_phy power_before=phys[0];struct ata_device device_before=d[0];
    uint32_t power_cmd=ahci_pci_mmio_read(&pci,0xd1000118,4).value&~UINT32_C(0xf0000000);
    assert(power_cmd==6);MM(0x118,power_cmd|UINT32_C(0x10000000));
    assert(ahci_pci_mmio_read(&pci,0xd1000118,4).value==6);
    assert(!memcmp(&phys[0],&power_before,sizeof power_before));
    assert(!memcmp(&d[0],&device_before,sizeof device_before));
    for(unsigned i=0;i<2;i++){
        unsigned p=0x100+i*0x80,clb=0x400+i*0x1000,fb=0x800+i*0x1000,table=0x3000+i*0x100;
        MM(p,clb);MM(p+8,fb);MM(p+0x14,1);MM(p+0x18,0x10);MM(p+0x18,0x11);
        put32(m.data+clb,5|(1u<<16));put32(m.data+clb+8,table);
        uint8_t *cf=m.data+table;cf[0]=0x27;cf[1]=0x80;cf[2]=i?0x25:0xc8;cf[7]=0x40;cf[12]=1;
        put32(cf+128,0x4000+i*512);put32(cf+140,511);MM(p+0x38,1);
    }
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_WAIT && m.data[0x4000]==0);
    CFG(4,1,6); /* Enable bus mastering, not a fabricated DMA completion. */
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
    assert(!memcmp(m.data+0x4000,media,512));MM(4,2);assert(ahci_pci_interrupt(&pci));
    CFG(5,1,4);assert(!ahci_pci_interrupt(&pci));CFG(5,1,0);assert(ahci_pci_interrupt(&pci));
    /* MSE fall affects decoding only; queued DMA continues with BME set. */
    CFG(4,1,4);assert(ahci_pci_mmio_read(&pci,0xd1000008,4).status==AHCI_PCI_NO_DECODE);
    assert(ahci_pci_step(&pci,3,1).status==AHCI_ISSUE_COMPLETE);
    assert(!memcmp(m.data+0x4200,media,512));CFG(4,1,6);
    /* Non-data VERIFY goes through PCI/HBA/scheduler and completes only after
     * actual backend reads. No payload DMA or descriptor interrupt occurs. */
    MM(0x110,1);MM(8,1);
    assert(rx[0].interrupt_status==0 && !(ahci_pci_mmio_read(&pci,0xd1000008,4).value&1));
    memset(m.data+0x4000,0x91,512); /* Distinct from media, detect stray payload DMA. */
    put32(m.data+0x400,5);put32(m.data+0x404,0xdeadbeef);m.data[0x3002]=0x42;
    MM(0x138,1);
    uint8_t snapshot[0x8000];
    for(unsigned bad=0;bad<5;bad++){
        if(bad==0)put32(m.data+0x400,5|(1u<<16));
        if(bad==1)m.data[0x3003]=1;
        if(bad==2){m.data[0x3004]=1;d[0].disk.size=1024;}
        if(bad==3)rx[0].fis_base=0x400; /* Completion DMA would alias headers. */
        if(bad==4)m.data[0x300f]=4; /* Command FIS must not assert SRST. */
        memcpy(snapshot,m.data,sizeof snapshot);struct ahci_receive old=rx[0];
        struct ahci_issue_result rejected=ahci_pci_step(&pci,3,0);
        assert(rejected.status==AHCI_ISSUE_STOP);
        assert(rejected.dispatch==(bad==2?AHCI_DMA_READ_BACKEND_ERROR:
            bad==3?AHCI_DMA_READ_REJECTED:AHCI_DMA_READ_UNSUPPORTED));
        assert(!memcmp(snapshot,m.data,sizeof snapshot) && !memcmp(&old,&rx[0],sizeof old));
        assert(!(ahci_pci_mmio_read(&pci,0xd1000008,4).value&1));
        put32(m.data+0x400,5);m.data[0x3003]=m.data[0x3004]=0;d[0].disk.size=512;
        rx[0].fis_base=0x800;d[0].control=0;m.data[0x300f]=0;
    }
    /* Carry nIEN through VERIFY, SET FEATURES, DMA writes, flush and PIO
     * below. Normal FIS/IRQ assertions must still hold for every operation. */
    assert(ata_device_control(&d[0],false,2)==ATA_DEVICE_CONTROL_ACCEPTED);
    m.data[0x300f]=2;
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
    const uint8_t completion[20]={0x34,0x40,0x40,0,0,0,0,0x40};
    assert(!memcmp(m.data+0x840,completion,20));
    for(unsigned i=0;i<4;i++)assert(m.data[0x404+i]==0);
    assert(!rx[0].ci && rx[0].slot==32 && rx[0].tfd==0x40 && rx[0].interrupt_status==1);
    assert(ahci_pci_mmio_read(&pci,0xd1000008,4).value&1);
    for(unsigned i=0;i<512;i++)assert(m.data[0x4000+i]==0x91);
    /* SET FEATURES / transfer mode changes device state through the same
     * non-data path; failed completion preflight must not change the mode. */
    m.data[0x3002]=0xef;m.data[0x3003]=3;m.data[0x3007]=0;m.data[0x300c]=0x45;
    MM(0x110,1);MM(8,1);MM(0x138,1);
    for(unsigned bad=0;bad<4;bad++){
        if(bad==0)rx[0].fis_base=0x400;
        if(bad==1)m.data[0x3004]=1;
        if(bad==2)m.data[0x300d]=1;
        if(bad==3)m.data[0x3003]=2; /* Write-cache enable is not implemented. */
        struct ata_device device_before=d[0];struct ahci_receive receive_before=rx[0];
        memcpy(snapshot,m.data,sizeof snapshot);
        struct ahci_issue_result rejected=ahci_pci_step(&pci,3,0);
        assert(rejected.status==AHCI_ISSUE_STOP);
        assert(rejected.dispatch==(bad==0?AHCI_DMA_READ_REJECTED:AHCI_DMA_READ_UNSUPPORTED));
        assert(!memcmp(&d[0],&device_before,sizeof device_before));
        assert(!memcmp(&rx[0],&receive_before,sizeof receive_before));
        assert(!memcmp(m.data,snapshot,sizeof snapshot));
        assert(!(ahci_pci_mmio_read(&pci,0xd1000008,4).value&1));
        rx[0].fis_base=0x800;m.data[0x3004]=0;m.data[0x300c]=0x45;m.data[0x300d]=0;m.data[0x3003]=3;
    }
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
    assert(d[0].transfer.dma_kind==0x40 && d[0].transfer.dma_mode==5);
    assert(!rx[0].ci && rx[0].interrupt_status==1 && (ahci_pci_mmio_read(&pci,0xd1000008,4).value&1));
    uint8_t set_completion[20]={0x34,0x40,0x40};
    assert(!memcmp(m.data+0x840,set_completion,20));
    for(unsigned i=0;i<4;i++)assert(m.data[0x404+i]==0);
    /* Reset-default policy uses guest-issued EF commands and commits only
     * after completion preflight. It must not reset current transfer state. */
    for(unsigned enable=1;enable<=2;enable++){
        MM(0x110,1);MM(8,1);
        m.data[0x3003]=enable==1?0xcc:0x66;m.data[0x300c]=0;
        MM(0x138,1);rx[0].fis_base=0x400;
        struct ata_device before_policy=d[0];
        struct ahci_receive before_receive=rx[0];memcpy(snapshot,m.data,sizeof snapshot);
        assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_STOP);
        assert(!memcmp(&d[0],&before_policy,sizeof before_policy));
        assert(!memcmp(&rx[0],&before_receive,sizeof before_receive));
        assert(!memcmp(m.data,snapshot,sizeof snapshot));
        rx[0].fis_base=0x800;
        assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
        assert(d[0].revert_defaults==(enable==1));
        assert(!memcmp(&d[0].transfer,&before_policy.transfer,sizeof d[0].transfer));
        assert(d[0].multiple_count==before_policy.multiple_count && !d[1].revert_defaults);
        assert(!rx[0].ci && rx[0].interrupt_status==1);
        assert(!memcmp(m.data+0x840,set_completion,20));
        assert(ahci_pci_mmio_read(&pci,0xd1000008,4).value&1);
        for(unsigned i=0;i<4;i++)assert(m.data[0x404+i]==0);
        /* Exercise the actual reset implementation on the state selected by
         * the guest command, without disturbing the ongoing PCI fixture. */
        struct ata_device reset_device=d[0];
        assert(ata_device_control(&reset_device,false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
        assert(reset_device.transfer.dma_kind==(enable==1?0:0x40));
        assert(reset_device.transfer.dma_mode==(enable==1?0:5));
    }
    MM(0x110,1);MM(8,1);m.data[0x3002]=0xc6;m.data[0x3003]=0;m.data[0x300c]=2;
    put32(m.data+0x404,0xdeadbeef);MM(0x138,1);
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE && d[0].multiple_count==2);
    assert(!rx[0].ci && rx[0].interrupt_status==1 && !memcmp(m.data+0x840,set_completion,20));
    for(unsigned i=0;i<4;i++)assert(m.data[0x404+i]==0);
    m.data[0x300c]=0;MM(0x138,1);
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE && !d[0].multiple_count);
    m.data[0x3002]=0xef;m.data[0x3003]=3;m.data[0x300c]=0x22;MM(0x138,1);
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
    assert(d[0].transfer.dma_kind==0x20 && d[0].transfer.dma_mode==2);
    m.data[0x300c]=1;MM(0x138,1);
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
    assert(!d[0].transfer.iordy && d[0].transfer.pio_mode==0);
    assert(d[1].transfer.dma_kind==0); /* Other device unchanged. */
    for(unsigned i=0;i<512;i++)assert(m.data[0x4000+i]==0x91);
    m.data[0x3003]=0;m.data[0x3007]=0x40;m.data[0x300c]=1;
    put32(m.data+0x400,5|(1u<<16));m.data[0x3002]=0x25;
    MM(0x138,1);MM(0x1b8,1);
    struct ahci_engine saved_e=e[0];struct ahci_receive saved_rx=rx[0];
    rx[1].slot=0; /* Fixture of active, not drainable work on the second port. */
    assert(ahci_pci_config_write(&pci,4,2,2)==AHCI_PCI_UNSUPPORTED);
    assert(pci.command==6 && !memcmp(&e[0],&saved_e,sizeof saved_e) && !memcmp(&rx[0],&saved_rx,sizeof saved_rx));
    rx[1].slot=32;CFG(4,2,2);
    for(unsigned i=0;i<2;i++)assert(!e[i].start && e[i].receive && !rx[i].ci && rx[i].slot==32);
    assert(rx[0].interrupt_status==1 && rx[1].interrupt_status==1 && ahci_pci_interrupt(&pci));
    struct ahci_pci saved=pci;
    assert(ahci_pci_config_write(&pci,4,2,0x100)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_write(&pci,5,1,0x100)==AHCI_PCI_UNSUPPORTED);
    assert(!memcmp(&pci,&saved,sizeof pci));
    assert(ahci_pci_config_read(&pci,0,4).status==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_read(&pci,UINT32_MAX,1).status==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_write(&pci,UINT32_MAX,1,0)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_config_read(&pci,4,4).status==AHCI_PCI_UNSUPPORTED); /* Status not modeled. */
    assert(ahci_pci_config_read(&pci,0x25,2).status==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_mmio_read(&pci,0xd1000004,2).status==AHCI_PCI_UNSUPPORTED);
    /* A well-formed unsupported ATA mode is a real taskfile error, not a
     * host-validation failure or a successful command retirement. */
    CFG(4,2,6);MM(0x118,0x11);MM(0x110,1);MM(0x190,1);MM(8,3);
    MM(0x114,0x40000001);
    put32(m.data+0x400,5);put32(m.data+0x404,0xdeadbeef);
    m.data[0x3002]=0xef;m.data[0x3003]=3;m.data[0x3007]=0;m.data[0x300c]=0x46;
    MM(0x138,1);struct ata_device unchanged=d[0];
    struct ahci_issue_result error=ahci_pci_step(&pci,3,0);
    assert(error.status==AHCI_ISSUE_DEVICE_ERROR && error.dispatch==AHCI_DMA_READ_DEVICE_ERROR);
    const uint8_t aborted[20]={0x34,0x40,0x41,4};
    assert(!memcmp(m.data+0x840,aborted,20) && !memcmp(&d[0],&unchanged,sizeof unchanged));
    assert(rx[0].tfd==0x441 && rx[0].ci==1 && rx[0].slot==0 && rx[0].fatal_taskfile);
    assert(rx[0].interrupt_status==0x40000000 && ahci_pci_interrupt(&pci));
    uint32_t prdbc;memcpy(&prdbc,m.data+0x404,4);assert(prdbc==0xdeadbeef);
    memcpy(snapshot,m.data,sizeof snapshot);
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_WAIT && !memcmp(snapshot,m.data,sizeof snapshot));
    MM(0x110,0x40000000);MM(8,1);assert(!ahci_pci_interrupt(&pci));
    assert(rx[0].fatal_taskfile && rx[0].ci==1); /* IRQ acknowledgment is not recovery. */
    uint64_t error_epoch=rx[0].generation;
    MM(0x118,0x11); /* Rewriting ST=1 cannot recover a failed command. */
    assert(rx[0].fatal_taskfile && rx[0].generation==error_epoch);
    for(unsigned busy=0;busy<3;busy++){
        struct ahci_receive original=rx[0];
        if(busy==0)rx[0].tfd|=0x80;
        if(busy==1)rx[0].pending=true;
        if(busy==2)rx[0].pio_active=true;
        struct ahci_receive held=rx[0];struct ahci_engine held_engine=e[0];
        assert(ahci_pci_mmio_write(&pci,3,0xd1000118,4,0x10)==AHCI_PCI_UNSUPPORTED);
        assert(!memcmp(&rx[0],&held,sizeof held) && !memcmp(&e[0],&held_engine,sizeof held_engine));
        rx[0]=original;
    }
    MM(0x118,0x10);
    assert(!rx[0].ci && rx[0].slot==32 && !rx[0].fatal_taskfile);
    assert(rx[0].generation==error_epoch+1 && rx[0].tfd==0x441);
    assert(ahci_pci_mmio_read(&pci,0xd1000118,4).value==0x4016);
    assert(ahci_pci_mmio_write(&pci,3,0xd1000118,4,0x20004017)==AHCI_PCI_UNSUPPORTED);
    assert(ahci_pci_mmio_read(&pci,0xd1000118,4).value==0x4016); /* ST remains clear. */
    assert(!memcmp(&d[0],&unchanged,sizeof unchanged) && !memcmp(m.data+0x840,aborted,20));
    memcpy(&prdbc,m.data+0x404,4);assert(prdbc==0xdeadbeef);
    MM(0x118,0x11);m.data[0x300c]=0x45;MM(0x138,1);
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
    assert(d[0].transfer.dma_kind==0x40 && d[0].transfer.dma_mode==5 && rx[0].tfd==0x40);
    /* Stop also preserves unacknowledged TFES; lifecycle and IRQ are distinct. */
    MM(0x110,1);MM(8,1);m.data[0x300c]=0x46;MM(0x138,1);
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_DEVICE_ERROR);
    MM(0x118,0x10);
    assert(rx[0].interrupt_status==0x40000000 && ahci_pci_interrupt(&pci));
    assert(!rx[0].fatal_taskfile && !rx[0].ci && rx[0].tfd==0x441);
    MM(0x110,0x40000000);MM(8,1);assert(!ahci_pci_interrupt(&pci));
    /* DMA write and explicit flush use the same PCI/controller path and a
     * disposable backing file. Failed operations cannot publish success. */
    MM(0x118,0x11);m.data[0x3002]=0xca;m.data[0x3003]=0;
    m.data[0x3007]=0x40;m.data[0x300c]=1;
    put32(m.data+0x400,5|0x40|(1u<<16));put32(m.data+0x308c,0x800001ff);
    memset(m.data+0x4000,0x5e,512);MM(0x138,1);
    memcpy(snapshot,m.data,sizeof snapshot);struct ahci_receive write_before=rx[0];
    struct ahci_issue_result write_result=ahci_pci_step(&pci,3,0);
    assert(write_result.status==AHCI_ISSUE_STOP && write_result.dispatch==AHCI_DMA_READ_BACKEND_ERROR);
    assert(!memcmp(snapshot,m.data,sizeof snapshot) && !memcmp(&rx[0],&write_before,sizeof write_before));
    uint8_t disk_after[512];assert(disk_backend_read(&disk,0,disk_after,512));assert(!memcmp(disk_after,media,512));
    d[0].disk.writable=true;
    put32(m.data+0x400,5|(1u<<16));
    assert(ahci_pci_step(&pci,3,0).dispatch==AHCI_DMA_READ_UNSUPPORTED);
    put32(m.data+0x400,5|0x40|(1u<<16));put32(m.data+0x3080,0x400);
    assert(ahci_pci_step(&pci,3,0).dispatch==AHCI_DMA_READ_REJECTED);
    assert(disk_backend_read(&disk,0,disk_after,512));assert(!memcmp(disk_after,media,512));
    put32(m.data+0x3080,0x4000);
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
    assert(disk_backend_read(&disk,0,disk_after,512));
    for(unsigned i=0;i<512;i++)assert(disk_after[i]==0x5e && m.data[0x4000+i]==0x5e);
    memcpy(&prdbc,m.data+0x404,4);assert(prdbc==512 && rx[0].interrupt_status==0x21 && !rx[0].ci);
    /* FUA must traverse actual write/flush before completion; stale status
     * from the preceding write cannot satisfy these cleared-cause checks. */
    MM(0x110,0x21);MM(8,1);m.data[0x3002]=0x3d;
    memset(m.data+0x4000,0x67,512);put32(m.data+0x404,0xdeadbeef);MM(0x138,1);
    d[0].disk.fd=-1;memcpy(snapshot,m.data,sizeof snapshot);write_before=rx[0];
    write_result=ahci_pci_step(&pci,3,0);
    assert(write_result.status==AHCI_ISSUE_STOP && write_result.dispatch==AHCI_DMA_READ_BACKEND_ERROR);
    assert(!memcmp(snapshot,m.data,sizeof snapshot) && !memcmp(&rx[0],&write_before,sizeof write_before));
    assert(!ahci_pci_interrupt(&pci));d[0].disk.fd=disk.fd;
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
    assert(disk_backend_read(&disk,0,disk_after,512));
    for(unsigned i=0;i<512;i++)assert(disk_after[i]==0x67);
    memcpy(&prdbc,m.data+0x404,4);assert(prdbc==512 && rx[0].interrupt_status==0x21 && !rx[0].ci);
    assert(!memcmp(m.data+0x840,completion,20));
    /* Restore the payload expected by the later PIO read check. */
    memset(m.data+0x4000,0x5e,512);MM(0x138,1);
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
    for(unsigned ext=0;ext<2;ext++){
        MM(0x110,0x21);MM(8,1);put32(m.data+0x400,5);put32(m.data+0x404,0xdeadbeef);
        m.data[0x3002]=ext?0xea:0xe7;m.data[0x3007]=m.data[0x300c]=0;MM(0x138,1);
        d[0].disk.fd=-1;memcpy(snapshot,m.data,sizeof snapshot);struct ahci_receive flush_before=rx[0];
        struct ahci_issue_result flush_result=ahci_pci_step(&pci,3,0);
        assert(flush_result.status==AHCI_ISSUE_STOP && flush_result.dispatch==AHCI_DMA_READ_BACKEND_ERROR);
        assert(!memcmp(snapshot,m.data,sizeof snapshot) && !memcmp(&flush_before,&rx[0],sizeof flush_before));
        d[0].disk.fd=disk.fd;
        assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
        memcpy(&prdbc,m.data+0x404,4);assert(!prdbc && !rx[0].ci && rx[0].interrupt_status==1);
        assert(!memcmp(m.data+0x840,set_completion,20));
    }
    /* Two-block PIO read: prefetch failure cannot publish setup or payload. */
    MM(0x110,1);MM(8,1);m.data[0x3002]=0x24;m.data[0x3007]=0x40;m.data[0x300c]=2;
    put32(m.data+0x400,5|(1u<<16));put32(m.data+0x308c,0x800003ff);
    d[0].disk.size=1024;memset(m.data+0x4000,0x9a,1024);MM(0x138,1);
    memcpy(snapshot,m.data,sizeof snapshot);struct ahci_receive pio_before=rx[0];
    struct ahci_issue_result pio_result=ahci_pci_step(&pci,3,0);
    assert(pio_result.status==AHCI_ISSUE_STOP && pio_result.dispatch==AHCI_DMA_READ_BACKEND_ERROR);
    assert(!memcmp(snapshot,m.data,sizeof snapshot) && !memcmp(&rx[0],&pio_before,sizeof pio_before));
    uint8_t second_sector[512];memset(second_sector,0x71,512);
    assert(disk_backend_write(&d[0].disk,512,second_sector,512) && disk_backend_flush(&d[0].disk));
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
    for(unsigned i=0;i<512;i++)assert(m.data[0x4000+i]==0x5e && m.data[0x4200+i]==0x71);
    memcpy(&prdbc,m.data+0x404,4);assert(prdbc==1024 && !rx[0].ci && rx[0].tfd==0x40);
    assert(rx[0].interrupt_status==0x22 && !rx[0].pio_active);
    const uint8_t pio_setup[20]={0x5f,0x60,0x48,0,0,0,0,0x40,0,0,0,0,0,0,0,0x40,0,2};
    assert(!memcmp(m.data+0x820,pio_setup,20));
    assert(!memcmp(m.data+0x840,snapshot+0x840,20)); /* No invented final D2H FIS. */
    /* PIO output needs a final status after both blocks and backend flush. */
    MM(0x110,0x22);MM(8,1);m.data[0x3002]=0x34;
    put32(m.data+0x400,5|0x40|(1u<<16));
    memset(m.data+0x4000,0x5b,512);memset(m.data+0x4200,0x8c,512);MM(0x138,1);
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_COMPLETE);
    uint8_t written[1024];assert(disk_backend_read(&d[0].disk,0,written,1024));
    for(unsigned i=0;i<512;i++)assert(written[i]==0x5b && written[512+i]==0x8c);
    const uint8_t pio_out_setup[20]={0x5f,0x40,0x48,0,0,0,0,0x40,0,0,0,0,0,0,0,0xc0,0,2};
    assert(!memcmp(m.data+0x820,pio_out_setup,20) && !memcmp(m.data+0x840,completion,20));
    memcpy(&prdbc,m.data+0x404,4);assert(prdbc==1024 && rx[0].interrupt_status==0x23 && !rx[0].ci);
    MM(0x110,0x23);MM(8,1);put32(m.data+0x404,0xdeadbeef);memset(m.data+0x840,0xa7,20);
    d[0].disk.fd=-1;MM(0x138,1);
    struct ahci_issue_result failed_write=ahci_pci_step(&pci,3,0);
    assert(failed_write.status==AHCI_ISSUE_STOP && failed_write.dispatch==AHCI_DMA_READ_BACKEND_PROGRESS_ERROR);
    assert(rx[0].ci==1 && rx[0].slot==0 && rx[0].tfd==0xc0 && rx[0].transferred==1024);
    assert(rx[0].interrupt_status==0x22 && !rx[0].pio_active);
    memcpy(&prdbc,m.data+0x404,4);assert(prdbc==0xdeadbeef);
    for(unsigned i=0;i<20;i++)assert(m.data[0x840+i]==0xa7);
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_WAIT);
    d[0].disk.fd=disk.fd;
    /* Guest MMIO reset cancels pending I/O, not committed media. */
    memcpy(snapshot,m.data,sizeof snapshot);
    uint64_t old_clb=rx[0].command_list,old_fb=rx[0].fis_base;
    uint16_t old_command=pci.command;
    uint64_t old_generation=rx[0].generation;
    MM(4,3);
    assert(ahci_pci_mmio_read(&pci,0xd1000004,4).value==0x80000001);
    assert(rx[0].generation==old_generation+1 && !rx[0].ci && !rx[0].pending);
    assert(rx[0].command_list==old_clb && rx[0].fis_base==old_fb);
    assert(pci.command==old_command && !ahci_pci_interrupt(&pci));
    assert(ahci_pci_step(&pci,3,0).status==AHCI_ISSUE_WAIT);
    assert(!memcmp(snapshot,m.data,sizeof snapshot));
    assert(ahci_hba_reset_step(&h));
    assert(ahci_pci_mmio_read(&pci,0xd1000004,4).value==0x80000000);
    assert(ahci_pci_mmio_read(&pci,0xd1000128,4).value==0);
    assert(!d[0].available && d[0].phase==ATA_DEVICE_HARD_RESET_ASSERTED);
    uint8_t after_reset[1024];assert(disk_backend_read(&d[0].disk,0,after_reset,sizeof after_reset));
    assert(!memcmp(after_reset,written,sizeof written));
    /* Guest port control holds actual OOB for more than the driver's 1 ms. */
    MM(0x12c,0x301);
    uint64_t reset_start=phys[0].time;
    for(unsigned i=0;i<4704;i++)assert(ahci_hba_phy_step(&h,0,3)==SATA_PHY_PROGRESS);
    assert(phys[0].time-reset_start>=3000000); /* ticks = 1/3 ns */
    assert(ahci_pci_mmio_read(&pci,0xd100012c,4).value==0x301);
    assert(ahci_pci_mmio_read(&pci,0xd1000128,4).value==0);
    assert(d[0].phase==ATA_DEVICE_HARD_RESET_ASSERTED);
    MM(0x12c,0x300);
    for(unsigned i=0;i<55;i++)assert(ahci_hba_phy_step(&h,0,3)==(i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
    assert(ahci_pci_mmio_read(&pci,0xd1000128,4).value==0x113);
    assert(d[0].phase==ATA_DEVICE_DIAGNOSTICS && !d[0].available);
    assert(!memcmp(snapshot,m.data,sizeof snapshot));
    MM(4,1);assert(ahci_pci_mmio_read(&pci,0xd100012c,4).value==0); /* HR resets SControl. */
    free(m.data);fclose(f);puts("AHCI PCI bridge: BAR, DMA/PIO, non-data, error recovery and BME stop passed");return 0;
}
