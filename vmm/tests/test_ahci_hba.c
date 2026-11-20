#include "ahci_hba.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t rd(struct ahci_hba *h,uint32_t a){struct ahci_port_read r=ahci_hba_read(h,a,4);assert(r.status==AHCI_ENGINE_OK);return r.value;}
int main(void){
    FILE *f=tmpfile();assert(f);uint8_t media[512];memset(media,0x59,sizeof media);
    assert(fwrite(media,1,512,f)==512 && !fflush(f));
    struct disk_backend disk={fileno(f),512,false};struct ata_device dev[2];
    struct guest_memory mem={calloc(1,0x8000),0x8000};assert(mem.data);
    struct ahci_receive rx[2]={{.generation=1,.slot=32,.tfd=0x40},{.generation=2,.slot=32,.tfd=0x40}};
    struct ahci_engine eng[2]={0};
    for(unsigned i=0;i<2;i++){
        assert(ata_device_init(&dev[i],&disk));
        assert(ata_device_control(&dev[i],false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
        assert(ata_device_control(&dev[i],false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
        assert(ata_device_run_diagnostics(&dev[i],dev[i].generation));
        assert(ata_device_accept_reset(&dev[i],dev[i].generation)); /* Ready fixture. */
        assert(ahci_engine_init(&eng[i],&rx[i],&mem,&dev[i],1));
    }
    uint32_t *sources[32]={0},masks[32]={0};sources[0]=&rx[0].interrupt_status;sources[31]=&rx[1].interrupt_status;
    masks[0]=masks[31]=0x7dc0007f;struct ahci_interrupt irq={0};
    assert(ahci_interrupt_init(&irq,0x80000001,sources,masks));
    struct ahci_port p0={&eng[0],&irq,0},p31={&eng[1],&irq,31};
    struct ahci_port *ports[32]={0};ports[0]=&p0;ports[31]=&p31;
    struct ahci_hba h={0};struct ahci_hba_host host={0x80000001,true,false};
    ports[31]=NULL;assert(!ahci_hba_init(&h,&irq,ports) && !h.irq);ports[31]=&p31;
    eng[1].device=&dev[0];assert(!ahci_hba_init(&h,&irq,ports) && !h.irq);eng[1].device=&dev[1];
    eng[1].issue.slots=2;assert(!ahci_hba_init(&h,&irq,ports) && !h.irq);eng[1].issue.slots=1;
    rx[1].address64=true;assert(!ahci_hba_init(&h,&irq,ports) && !h.irq);rx[1].address64=false;
    p31.index=30;assert(!ahci_hba_init(&h,&irq,ports) && !h.irq);p31.index=31;
    assert(ahci_hba_init(&h,&irq,ports));assert(!ahci_hba_init(&h,&irq,ports));
#define WR(a,v) assert(ahci_hba_write(&h,&host,a,4,v)==AHCI_ENGINE_OK)
    assert(rd(&h,0x0c)==0x80000001 && rd(&h,4)==0x80000000);
    WR(0x0c,0);assert(rd(&h,0x0c)==0x80000001);
    for(unsigned i=0;i<2;i++){
        uint32_t port=i?0x1080:0x100,clb=0x400+i*0x1000,fb=0x800+i*0x1000;
        uint32_t table=0x3000+i*0x100,data=0x4000+i*0x200;
        WR(port,clb);WR(port+8,fb);WR(port+0x14,1);WR(port+0x18,0x10);WR(port+0x18,0x11);
        put32(mem.data+clb,5|(1u<<16));put32(mem.data+clb+8,table);
        uint8_t *cf=mem.data+table;cf[0]=0x27;cf[1]=0x80;cf[2]=0x25;cf[7]=0x40;cf[12]=1;
        put32(cf+128,data);put32(cf+140,511);WR(port+0x38,1);
    }
    assert(rd(&h,0x138)==1 && rd(&h,0x10b8)==1 && !rd(&h,8));
    host.bus_master=false;assert(ahci_hba_step(&h,&host,0).status==AHCI_ISSUE_WAIT);host.bus_master=true;
    host.active_links=1;assert(ahci_hba_step(&h,&host,31).status==AHCI_ISSUE_WAIT);host.active_links=0x80000001;
    assert(ahci_hba_step(&h,&host,0).status==AHCI_ISSUE_COMPLETE);
    assert(ahci_hba_step(&h,&host,31).status==AHCI_ISSUE_COMPLETE);
    assert(!memcmp(mem.data+0x4000,media,512) && !memcmp(mem.data+0x4200,media,512));
    assert(rd(&h,8)==0x80000001 && !ahci_hba_interrupt(&h,&host));
    WR(4,2);assert(rd(&h,4)==0x80000002 && ahci_hba_interrupt(&h,&host));
    host.pci_interrupt_disabled=true;assert(!ahci_hba_interrupt(&h,&host));host.pci_interrupt_disabled=false;
    WR(8,0xffffffff);assert(rd(&h,8)==0x80000001); /* Sources reassert sticky latch. */
    WR(0x110,1);WR(8,1);assert(rd(&h,8)==0x80000000 && rd(&h,0x1090)==1);
    WR(0x1090,1);assert(rd(&h,8)==0x80000000);WR(8,0x80000000);assert(!rd(&h,8));
    WR(4,0x80000006);assert(rd(&h,4)==0x80000002); /* MRSM RO, AE stays one. */
    struct ahci_hba old=h;
    assert(ahci_hba_write(&h,&host,4,4,1)==AHCI_ENGINE_UNSUPPORTED);
    assert(!memcmp(&old,&h,sizeof h)); /* HR must not also clear IE. */
    assert(ahci_hba_read(&h,0,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_read(&h,0x10,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_read(&h,0x180,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_read(&h,0x1100,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_read(&h,0x101,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_write(&h,&host,4,2,2)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_step(&h,&host,32).status==AHCI_ISSUE_INVALID);
    WR(4,0);assert(rd(&h,4)==0x80000000);
    /* Internal reset phase, deliberately not GHC.HR completion. Cancel a
     * queued command plus receiver-owned work without DMA or disk changes. */
    WR(4,2);WR(0x138,1);WR(0x10b8,1);
    assert(ahci_hba_step(&h,&host,0).status==AHCI_ISSUE_COMPLETE);
    assert(ahci_hba_step(&h,&host,31).status==AHCI_ISSUE_COMPLETE);
    assert(rd(&h,0x110)==1 && rd(&h,0x1090)==1 && rd(&h,8)==0x80000001);
    assert(ahci_hba_interrupt(&h,&host));
    WR(0x138,1);WR(0x10b8,1); /* Queue fresh work while real completion causes remain. */
    rx[0].slot=0;rx[0].tfd=0x80;
    const uint8_t completion[20]={0x34,0x40,0x40};
    assert(ahci_receive_d2h(&rx[0],rx[0].generation,true,completion,20)==AHCI_RECEIVE_ACCEPTED);
    rx[1].pio_active=true;rx[1].pio_input=true;rx[1].pio_count=512;rx[1].fatal_taskfile=true;
    eng[1].reset_pending=true;eng[1].reset_device_generation=dev[1].generation;
    eng[1].reset_receiver_generation=rx[1].generation;
    uint8_t ram_before[0x8000];memcpy(ram_before,mem.data,sizeof ram_before);
    struct ata_device dev_before[2];memcpy(dev_before,dev,sizeof dev);
    struct ahci_receive saved_rx[2];struct ahci_engine saved_eng[2];
    uint64_t old_generation=rx[1].generation;
    rx[1].generation=eng[1].issue.generation=UINT64_MAX;
    memcpy(saved_rx,rx,sizeof rx);memcpy(saved_eng,eng,sizeof eng);
    struct ahci_interrupt saved_irq=irq;struct ahci_hba saved_hba=h;
    assert(!ahci_hba_reset_registers(&h)); /* Late port cannot wrap token. */
    assert(!memcmp(saved_rx,rx,sizeof rx) && !memcmp(saved_eng,eng,sizeof eng));
    assert(!memcmp(&saved_irq,&irq,sizeof irq) && !memcmp(&saved_hba,&h,sizeof h));
    rx[1].generation=eng[1].issue.generation=old_generation;
    memcpy(saved_rx,rx,sizeof rx);
    assert(ahci_hba_reset_registers(&h));
    assert(rd(&h,4)==0x80000000 && rd(&h,8)==0 && rd(&h,12)==0x80000001);
    assert(!ahci_hba_interrupt(&h,&host));
    for(unsigned i=0;i<2;i++){
        uint32_t base=i?0x1080:0x100;
        assert(rx[i].generation==saved_rx[i].generation+1 && eng[i].issue.generation==rx[i].generation);
        assert(rx[i].command_list==saved_rx[i].command_list && rx[i].fis_base==saved_rx[i].fis_base);
        assert(rd(&h,base+0x18)==0 && rd(&h,base+0x14)==0 && rd(&h,base+0x10)==0);
        assert(rd(&h,base+0x20)==0x7f && rd(&h,base+0x24)==UINT32_MAX && rd(&h,base+0x38)==0);
        assert(!rx[i].pending && !rx[i].pio_active && !rx[i].fatal_taskfile && !rx[i].transferred);
        assert(rx[i].slot==32 && rx[i].update_signature && !eng[i].reset_pending);
        assert(!eng[i].reset_receiver_generation && !eng[i].reset_device_generation);
        assert(ahci_receive_publish(&rx[i],&mem,saved_rx[i].generation,true)==AHCI_RECEIVE_REJECTED);
        assert(ahci_hba_step(&h,&host,i?31:0).status==AHCI_ISSUE_WAIT);
    }
    assert(!memcmp(ram_before,mem.data,sizeof ram_before) && !memcmp(dev_before,dev,sizeof dev));
    assert(ahci_hba_write(&h,&host,4,4,1)==AHCI_ENGINE_UNSUPPORTED); /* Public HR lifecycle still incomplete. */
    assert(ahci_hba_reset_registers(&h)); /* Another reset advances tokens again. */
    for(unsigned i=0;i<2;i++)assert(rx[i].generation==saved_rx[i].generation+2);
    /* Coordinated reset: device and receiver epochs must commit together. */
    memcpy(saved_rx,rx,sizeof rx);memcpy(saved_eng,eng,sizeof eng);
    memcpy(dev_before,dev,sizeof dev);saved_irq=irq;
    dev[1].generation=UINT64_MAX;
    assert(!ahci_hba_comreset_begin(&h));
    assert(!memcmp(saved_rx,rx,sizeof rx) && !memcmp(saved_eng,eng,sizeof eng));
    assert(!memcmp(&dev[0],&dev_before[0],sizeof dev[0]) && dev[1].generation==UINT64_MAX);
    assert(!memcmp(&saved_irq,&irq,sizeof irq));dev[1]=dev_before[1];
    rx[1].generation=eng[1].issue.generation=UINT64_MAX;
    assert(!ahci_hba_comreset_begin(&h));
    assert(!memcmp(dev_before,dev,sizeof dev) && rx[0].generation==saved_rx[0].generation);
    rx[1]=saved_rx[1];eng[1]=saved_eng[1];
    assert(ahci_hba_comreset_begin(&h));
    for(unsigned i=0;i<2;i++){
        struct ahci_engine_host active={true,true,true};
        uint64_t rg=rx[i].generation,dg=dev[i].generation;
        assert(rg==saved_rx[i].generation+1 && dg==dev_before[i].generation+1);
        assert(dev[i].phase==ATA_DEVICE_HARD_RESET_ASSERTED && !dev[i].available);
        assert(eng[i].reset_pending && eng[i].reset_hardware && !eng[i].start);
        assert(ahci_engine_reset_progress(&eng[i],&active,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_WAIT);
        assert(!ahci_engine_comreset_release(&eng[i],rg-1,dg));
        assert(!ahci_engine_comreset_release(&eng[i],rg,dg-1));
        assert(ahci_engine_comreset_release(&eng[i],rg,dg));
        assert(!ahci_engine_comreset_release(&eng[i],rg,dg));
        assert(ahci_engine_control(&eng[i],&active,false,true)==AHCI_ENGINE_OK);
        assert(ahci_engine_control(&eng[i],&active,true,true)==AHCI_ENGINE_UNSUPPORTED);
        active.link_active=false;
        assert(ahci_engine_reset_progress(&eng[i],&active,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_WAIT);
        assert(dev[i].phase==ATA_DEVICE_DIAGNOSTICS);active.link_active=true;
        if(i)dev[i].disk.size=1024; /* One failed backend must not become ready. */
        assert(ahci_engine_reset_progress(&eng[i],&active,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_DIAGNOSED);
        assert(ahci_engine_reset_progress(&eng[i],&active,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_NEEDS_INTERRUPT);
        assert(!rx[i].pending && !dev[i].available);
        /* Explicit I inputs are transport fixtures, not a reset-I policy. */
        enum ahci_reset_interrupt input=i?AHCI_RESET_INTERRUPT_ASSERTED:AHCI_RESET_INTERRUPT_CLEAR;
        assert(ahci_engine_reset_progress(&eng[i],&active,input)==AHCI_RESET_DELIVERED);
        assert(!eng[i].reset_pending && !eng[i].reset_hardware && rx[i].pending && !rx[i].running);
        assert(rx[i].signature==0x101 && dev[i].available==!i);
        active.bus_master=false;
        assert(ahci_engine_receive(&eng[i],&active)==AHCI_RECEIVE_DEFERRED);
        active.bus_master=true;
        assert(ahci_engine_receive(&eng[i],&active)==AHCI_RECEIVE_PUBLISHED);
        assert(mem.data[rx[i].fis_base+0x41]==(i?0x40:0));
        assert(rx[i].tfd==(i?0u:0x140u) && !rx[i].ci);
        assert(ahci_engine_control(&eng[i],&active,true,true)==(i?AHCI_ENGINE_UNSUPPORTED:AHCI_ENGINE_OK));
    }
    memset(mem.data+0x4000,0x91,512);WR(0x138,1);
    assert(ahci_hba_step(&h,&host,0).status==AHCI_ISSUE_COMPLETE);
    assert(!memcmp(mem.data+0x4000,media,512)); /* Actual I/O after coordinated reset. */
    /* Bind real digital PHY owners; host.active_links must no longer be able
     * to invent readiness. Coordinated reset ties PHY and ATA lifecycle. */
    WR(0x118,0x10);WR(0x118,0);WR(0x1098,0);dev[1].disk.size=512;
    struct sata_phy phys[2]={0};
    assert(sata_phy_init(&phys[0],0) && sata_phy_init(&phys[1],0));
    struct sata_phy *links[32]={0};links[0]=&phys[0];
    assert(!ahci_hba_bind_phys(&h,links));links[31]=&phys[0];
    assert(!ahci_hba_bind_phys(&h,links));links[31]=&phys[1];
    assert(ahci_hba_bind_phys(&h,links));assert(!ahci_hba_bind_phys(&h,links));
    /* Original ahci_power_up writes ICC Active even without staggered spinup.
     * This fixed-powered profile must preserve RO SUD/POD and must not invent
     * PHY readiness when accepting that write during negotiation. */
    assert(rd(&h,0x118)==6);
    struct sata_phy power_phy=phys[0];struct ata_device power_device=dev[0];
    WR(0x118,0x10000006);assert(rd(&h,0x118)==6);
    assert(!memcmp(&phys[0],&power_phy,sizeof power_phy));
    assert(!memcmp(&dev[0],&power_device,sizeof power_device));
    WR(0x118,0);assert(rd(&h,0x118)==6);
    assert(ahci_hba_write(&h,&host,0x118,4,0x20000016)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_write(&h,&host,0x118,4,0x60000016)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_write(&h,&host,0x118,4,0x80000016)==AHCI_ENGINE_UNSUPPORTED);
    assert(rd(&h,0x118)==6); /* Unsupported Partial cannot enable FRE. */
    assert(rd(&h,0)==0x14801f && rd(&h,0x128)==0 && rd(&h,0x10a8)==0);
    /* Fixed virtual register-layout revision, not an observed HM75 version. */
    assert(rd(&h,0x10)==0x10301 && rd(&h,0x24)==0);
    struct ahci_hba discovery_before=h;
    WR(0x10,0xffffffff);WR(0x24,0xffffffff);
    assert(rd(&h,0x10)==0x10301 && rd(&h,0x24)==0);
    assert(!memcmp(&h,&discovery_before,sizeof h));
    assert(ahci_hba_read(&h,0x10,2).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_read(&h,0x24,8).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_write(&h,&host,0x11,4,0)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_write(&h,&host,0x24,1,0)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_read(&h,0x28,4).status==AHCI_ENGINE_UNSUPPORTED);

    WR(0,UINT32_MAX);WR(0x128,UINT32_MAX);assert(rd(&h,0)==0x14801f && rd(&h,0x128)==0);
    phys[1].handshake.generation=h.phy_generation[31]=UINT64_MAX;
    struct sata_phy phy_before[2];memcpy(phy_before,phys,sizeof phys);
    memcpy(dev_before,dev,sizeof dev);memcpy(saved_rx,rx,sizeof rx);
    assert(!ahci_hba_comreset_begin(&h));
    assert(ahci_hba_write(&h,&host,4,4,3)==AHCI_ENGINE_INVALID);
    assert(!h.reset_requested);
    assert(!memcmp(phys,phy_before,sizeof phys) && !memcmp(dev,dev_before,sizeof dev));
    assert(!memcmp(rx,saved_rx,sizeof rx));
    phys[1].handshake.generation=h.phy_generation[31]=1;
    memcpy(saved_eng,eng,sizeof eng);memcpy(saved_rx,rx,sizeof rx);
    memcpy(phy_before,phys,sizeof phys);memcpy(dev_before,dev,sizeof dev);
    saved_hba=h;saved_irq=irq;
    rx[1].generation=eng[1].issue.generation=UINT64_MAX;
    assert(ahci_hba_write(&h,&host,4,4,3)==AHCI_ENGINE_INVALID);
    assert(!memcmp(&h,&saved_hba,sizeof h) && !memcmp(&irq,&saved_irq,sizeof irq));
    assert(!memcmp(phys,phy_before,sizeof phys) && !memcmp(dev,dev_before,sizeof dev));
    assert(!memcmp(&rx[0],&saved_rx[0],sizeof rx[0]));
    assert(!memcmp(&eng[0],&saved_eng[0],sizeof eng[0]));
    rx[1]=saved_rx[1];eng[1]=saved_eng[1];
    assert(ahci_hba_comreset_begin(&h));
    assert(!dev[0].available && !dev[1].available);
    dev[0].generation++;phy_before[0]=phys[0];
    assert(ahci_hba_phy_step(&h,0,3)==SATA_PHY_REJECTED);
    assert(!memcmp(&phys[0],&phy_before[0],sizeof phys[0]));dev[0].generation--;
    /* A host ALIGN timeout cannot restart only the PHY while retaining ATA
     * and receiver epochs from the previous reset. Reject it atomically. */
    for(unsigned i=0;i<48;i++)assert(ahci_hba_phy_step(&h,0,3)==SATA_PHY_PROGRESS);
    for(unsigned i=0;i<32767;i++)assert(ahci_hba_phy_step(&h,0,1)==SATA_PHY_PROGRESS);
    memcpy(phy_before,phys,sizeof phys);memcpy(dev_before,dev,sizeof dev);
    memcpy(saved_rx,rx,sizeof rx);memcpy(saved_eng,eng,sizeof eng);
    saved_hba=h;
    assert(ahci_hba_phy_step(&h,0,1)==SATA_PHY_UNSUPPORTED);
    assert(!memcmp(phys,phy_before,sizeof phys) && !memcmp(dev,dev_before,sizeof dev));
    assert(!memcmp(rx,saved_rx,sizeof rx) && !memcmp(eng,saved_eng,sizeof eng));
    assert(!memcmp(&h,&saved_hba,sizeof h));
    /* Guest HR is a request, not a read-driven completion. It cancels work
     * and resets ports atomically; explicit scheduler progress retires HR. */
    WR(4,3);assert(rd(&h,4)==0x80000001);
    memcpy(phy_before,phys,sizeof phys);memcpy(dev_before,dev,sizeof dev);
    memcpy(saved_rx,rx,sizeof rx);memcpy(saved_eng,eng,sizeof eng);
    WR(4,1);WR(4,0); /* Repeated one and zero do not restart or clear HR. */
    assert(ahci_hba_write(&h,&host,4,4,2)==AHCI_ENGINE_UNSUPPORTED);
    assert(!ahci_hba_comreset_begin(&h) && !ahci_hba_reset_registers(&h));
    assert(rd(&h,4)==0x80000001);
    assert(ahci_hba_step(&h,&host,0).status==AHCI_ISSUE_WAIT);
    assert(ahci_hba_phy_step(&h,0,3)==SATA_PHY_WAIT);
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_WAIT);
    assert(!memcmp(phys,phy_before,sizeof phys) && !memcmp(dev,dev_before,sizeof dev));
    assert(!memcmp(rx,saved_rx,sizeof rx) && !memcmp(eng,saved_eng,sizeof eng));
    assert(ahci_hba_write(&h,&host,0x118,4,0x10)==AHCI_ENGINE_UNSUPPORTED);
    dev[0].generation++;assert(!ahci_hba_reset_step(&h));
    assert(rd(&h,4)==0x80000001);dev[0].generation--;
    rx[0].generation++;eng[0].issue.generation++;
    assert(!ahci_hba_reset_step(&h) && rd(&h,4)==0x80000001);
    rx[0].generation--;eng[0].issue.generation--;
    assert(rd(&h,0x10)==0x10301 && rd(&h,0x24)==0); /* HR pending. */
    assert(ahci_hba_reset_step(&h));assert(rd(&h,4)==0x80000000);
    assert(rd(&h,0x10)==0x10301 && rd(&h,0x24)==0);
    assert(rd(&h,0x118)==6 && rd(&h,0x1098)==6);
    assert(!ahci_hba_reset_step(&h));
    for(unsigned n=0;n<2;n++){
        unsigned port=n?31:0;uint32_t base=n?0x1080:0x100;
        WR(base+0x14,0x400040);WR(4,2);
        assert(rd(&h,base+0x30)==0 && rd(&h,base+0x20)==0x7f);
        assert(ahci_hba_read(&h,base+0x30,2).status==AHCI_ENGINE_UNSUPPORTED);
        assert(ahci_hba_write(&h,&host,base+0x30,2,UINT32_MAX)==AHCI_ENGINE_UNSUPPORTED);
        assert(ahci_hba_reset_progress(&h,&host,port,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_WAIT);
        for(unsigned i=0;i<55;i++){
            assert(ahci_hba_phy_step(&h,port,3)==(i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
            assert(!dev[n].available);
            if(i==11){
                assert(dev[n].phase==ATA_DEVICE_DIAGNOSTICS);
                assert(ahci_hba_reset_progress(&h,&host,port,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_WAIT);
                assert(dev[n].phase==ATA_DEVICE_DIAGNOSTICS);
            }
            if(i==19){
                assert(rd(&h,base+0x28)==1 && rd(&h,base+0x20)==0xff);
                assert(rd(&h,base+0x30)==0x4000000 && (rd(&h,base+0x10)&0x40));
                WR(base+0x30,0x10000);assert(rd(&h,base+0x30)==0x4000000);
                assert(rd(&h,8)&(UINT32_C(1)<<port));
                WR(base+0x10,0x40);assert(rd(&h,base+0x10)&0x40);
                WR(base+0x30,0x4000000);assert(!(rd(&h,base+0x10)&0x40));
                assert(rd(&h,8)&(UINT32_C(1)<<port));
                WR(8,UINT32_C(1)<<port);
                assert(!(rd(&h,8)&(UINT32_C(1)<<port)));
            }
            if(i>19)assert(!(rd(&h,base+0x30)&0x4000000)); /* No poll/step relatch. */
            if(i<54)assert(rd(&h,base+0x28)!=0x113);
        }
        assert(rd(&h,base+0x28)==0x113);
        assert(rd(&h,base+0x30)==0x10000 && (rd(&h,base+0x10)&0x400000));
        WR(base+0x10,0x400000);assert(rd(&h,base+0x10)&0x400000);
        WR(base+0x30,0x10000);assert(!(rd(&h,base+0x10)&0x400000));
        assert(rd(&h,8)&(UINT32_C(1)<<port));
        WR(8,UINT32_C(1)<<port);assert(!(rd(&h,8)&(UINT32_C(1)<<port)));
        host.active_links=0; /* Derived link state, not the external mask. */
        assert(ahci_hba_reset_progress(&h,&host,port,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_DIAGNOSED);
        assert(ahci_hba_reset_progress(&h,&host,port,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_NEEDS_INTERRUPT);
        assert(!dev[n].available && !rx[n].pending);
        /* I=0 remains an explicit fixture, not a discovered endpoint policy. */
        assert(ahci_hba_reset_progress(&h,&host,port,AHCI_RESET_INTERRUPT_CLEAR)==AHCI_RESET_DELIVERED);
        struct ahci_engine_host real={true,true,true};
        WR(base+0x18,0x10);
        assert(ahci_port_receive(h.ports[port],&real)==AHCI_RECEIVE_PUBLISHED);
    }
    WR(0x118,0x11);memset(mem.data+0x4000,0,512);WR(0x138,1);
    assert(ahci_hba_step(&h,&host,0).status==AHCI_ISSUE_COMPLETE);
    assert(!memcmp(mem.data+0x4000,media,512));
    /* Port reset is not HBA reset: preserve FRE, bases, IRQs and other port. */
    assert(ahci_hba_write(&h,&host,0x12c,4,0x301)==AHCI_ENGINE_UNSUPPORTED); /* ST=1 */
    assert(ahci_hba_write(&h,&host,0x12c,4,0x304)==AHCI_ENGINE_UNSUPPORTED);
    WR(0x118,0x10);
    for(unsigned fault=0;fault<4;fault++){
        struct ahci_receive original_rx=rx[0];struct ata_device original_dev=dev[0];
        struct sata_phy original_phy=*h.phys[0];struct ahci_engine original_eng=eng[0];
        uint64_t original_pg=h.phy_generation[0];
        if(fault==0){rx[0].generation=UINT64_MAX;eng[0].issue.generation=UINT64_MAX;}
        if(fault==1)dev[0].generation=UINT64_MAX;
        if(fault==2){h.phys[0]->handshake.generation=UINT64_MAX;h.phy_generation[0]=UINT64_MAX;}
        if(fault==3)rx[0].pending=true;
        struct ahci_receive rejected_rx=rx[0];struct ata_device rejected_dev=dev[0];
        struct sata_phy rejected_phy=*h.phys[0];struct ahci_hba rejected_h=h;
        assert(ahci_hba_write(&h,&host,0x12c,4,0x301)!=AHCI_ENGINE_OK);
        if(fault!=1) /* Offline does not advance the device epoch. */
            assert(ahci_hba_write(&h,&host,0x12c,4,0x304)!=AHCI_ENGINE_OK);
        assert(!memcmp(&rejected_rx,&rx[0],sizeof rejected_rx));
        assert(!memcmp(&rejected_dev,&dev[0],sizeof rejected_dev));
        assert(!memcmp(&rejected_phy,h.phys[0],sizeof rejected_phy));
        assert(!memcmp(&rejected_h,&h,sizeof rejected_h));
        rx[0]=original_rx;dev[0]=original_dev;*h.phys[0]=original_phy;eng[0]=original_eng;
        h.phy_generation[0]=original_pg;
    }
    struct ata_device other_device=dev[1];struct ahci_receive other_rx=rx[1];
    struct sata_phy other_phy=*h.phys[31];
    /* Ready -> offline: preserve ATA and register state, latch only actual
     * PhyRdy loss, and cancel stale receiver/PHY events. */
    struct ata_device before_offline=dev[0];uint32_t before_tfd=rx[0].tfd;
    uint32_t before_sig=rx[0].signature;uint64_t before_epoch=rx[0].generation;
    WR(0x130,UINT32_MAX);WR(0x110,UINT32_MAX);WR(8,UINT32_MAX);
    WR(0x12c,0x304);
    assert(rd(&h,0x128)==4 && rx[0].generation==before_epoch+1);
    assert(rx[0].tfd==before_tfd && rx[0].signature==before_sig);
    assert(!memcmp(&before_offline,&dev[0],sizeof before_offline));
    assert(rd(&h,0x130)==0x10000 && rd(&h,0x110)==0x400000);
    WR(0x110,UINT32_MAX);assert(rd(&h,0x110)==0x400000);
    WR(0x130,0x10000);assert(rd(&h,0x110)==0);
    assert(!memcmp(&other_device,&dev[1],sizeof other_device));
    assert(!memcmp(&other_rx,&rx[1],sizeof other_rx));
    assert(!memcmp(&other_phy,h.phys[31],sizeof other_phy));
    uint64_t clb_saved=rx[0].command_list,fb_saved=rx[0].fis_base,rg_saved=rx[0].generation;
    uint32_t sig_saved=rx[0].signature,ie_saved=rd(&h,0x114),is_saved=rd(&h,0x110);
    rx[0].tfd=0x440; /* Preserve ERR byte while resetting STS. */
    WR(0x12c,0x301);
    assert(rd(&h,0x12c)==0x301 && rd(&h,0x120)==0x47f && rd(&h,0x128)==0);
    assert(rd(&h,0x118)==0x4016 && rd(&h,0x114)==ie_saved);
    assert(rx[0].command_list==clb_saved && rx[0].fis_base==fb_saved && rx[0].signature==sig_saved);
    assert(rx[0].generation==rg_saved+1 && rx[0].update_signature);
    assert((rd(&h,0x110)&is_saved)==is_saved && !(rd(&h,0x130)&0x10000));
    uint64_t dg=dev[0].generation,pg=h.phy_generation[0];
    WR(0x12c,0x301);assert(dev[0].generation==dg && h.phy_generation[0]==pg);
    for(unsigned i=0;i<24;i++){
        assert(ahci_hba_phy_step(&h,0,3)==SATA_PHY_PROGRESS);
        assert(rd(&h,0x128)==0 && dev[0].phase==ATA_DEVICE_HARD_RESET_ASSERTED);
        assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_WAIT);
    }
    struct sata_phy held_copy=*h.phys[0];struct ata_device held_device=dev[0];
    for(unsigned i=0;i<4;i++)assert(rd(&h,0x12c)==0x301);
    assert(!memcmp(&held_copy,h.phys[0],sizeof held_copy));
    assert(!memcmp(&held_device,&dev[0],sizeof held_device));
    assert(ahci_hba_write(&h,&host,0x12c,4,0x304)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_write(&h,&host,0x12c,2,0)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_hba_write(&h,&host,0x12c,4,0x800)==AHCI_ENGINE_UNSUPPORTED);
    assert(rd(&h,0x12c)==0x301 && !memcmp(&held_copy,h.phys[0],sizeof held_copy));
    WR(0x12c,0x300);assert(dev[0].phase==ATA_DEVICE_HARD_RESET_ASSERTED);
    for(unsigned i=0;i<55;i++)assert(ahci_hba_phy_step(&h,0,3)==(i==54?SATA_PHY_READY:SATA_PHY_PROGRESS));
    assert(dev[0].phase==ATA_DEVICE_DIAGNOSTICS && rd(&h,0x128)==0x113);
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_DIAGNOSED);
    assert(ahci_hba_reset_progress(&h,&host,0,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_NEEDS_INTERRUPT);
    assert(!memcmp(&other_device,&dev[1],sizeof other_device));
    assert(!memcmp(&other_rx,&rx[1],sizeof other_rx));
    assert(!memcmp(&other_phy,h.phys[31],sizeof other_phy));
    assert(sata_phy_restart(&phys[0],phys[0].time)); /* Unauthorized owner epoch. */
    assert(ahci_hba_read(&h,0x128,4).status==AHCI_ENGINE_INVALID);
    free(mem.data);fclose(f);puts("AHCI global routing, timed PHY, derived capability/status and reset lifecycle passed");
    return 0;
}
