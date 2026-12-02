#include "ahci_port.h"
#include "ahci_control.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t read32(struct ahci_port *p,unsigned off){
    struct ahci_port_read r=ahci_port_read(p,off,4);assert(r.status==AHCI_ENGINE_OK);return r.value;
}
int main(void){
    FILE *f=tmpfile();assert(f);uint8_t media[512];memset(media,0x73,sizeof media);
    assert(fwrite(media,1,sizeof media,f)==sizeof media && !fflush(f));
    struct disk_backend disk={fileno(f),512,false};struct ata_device d;
    assert(ata_device_init(&d,&disk));
    assert(ata_device_control(&d,false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_control(&d,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&d,d.generation));
    struct guest_memory m={calloc(1,0x4000),0x4000};assert(m.data);
    struct ahci_receive rx={.generation=1,.slot=32,.address64=true,.tfd=0x80};
    struct ahci_engine e={0};assert(ahci_engine_init(&e,&rx,&m,&d,32));
    struct ahci_interrupt irq={0};uint32_t *sources[32]={&rx.interrupt_status};
    uint32_t masks[32]={0x7dc0007f};assert(ahci_interrupt_init(&irq,1,sources,masks));
    struct ahci_port p={&e,&irq,0};struct ahci_engine_host h={true,true,true};
#define WRITE(o,v) assert(ahci_port_write(&p,&h,o,4,v)==AHCI_ENGINE_OK)
    /* Split writes must retain temporarily unmapped addresses, not validate
     * guest RAM until activation. Alignment bits are RO zero. */
    WRITE(4,1);WRITE(0,0x7ff);assert(read32(&p,4)==1 && read32(&p,0)==0x400);
    WRITE(12,2);WRITE(8,0x8ff);assert(read32(&p,12)==2 && read32(&p,8)==0x800);
    assert(ahci_port_write(&p,&h,0x18,4,0x10)==AHCI_ENGINE_UNSUPPORTED);
    assert(read32(&p,0x18)==0);WRITE(4,0);WRITE(12,0);
    const uint8_t reset[20]={0x34,0,0x40,1,1,0,0,0,0,0,0,0,1};
    assert(ahci_engine_d2h(&e,reset,20)==AHCI_RECEIVE_ACCEPTED);
    assert(read32(&p,0x24)==0x101 && read32(&p,0x20)==0x80);
    WRITE(0x20,0);WRITE(0x24,0);assert(read32(&p,0x20)==0x80 && read32(&p,0x24)==0x101);
    WRITE(0x18,0x10);assert(read32(&p,0x18)==0x4010);
    assert(ahci_port_write(&p,&h,8,4,0x900)==AHCI_ENGINE_UNSUPPORTED);
    h.bus_master=false;assert(ahci_port_receive(&p,&h)==AHCI_RECEIVE_DEFERRED);
    assert(rx.pending && m.data[0x840]==0);h.bus_master=true;
    assert(ahci_port_receive(&p,&h)==AHCI_RECEIVE_PUBLISHED);
    assert(!memcmp(m.data+0x840,reset,20));assert(ata_device_accept_reset(&d,d.generation));
    put32(m.data+0x7e0,5|(1u<<16));put32(m.data+0x7e8,0x1000);
    uint8_t *cf=m.data+0x1000;cf[0]=0x27;cf[1]=0x80;cf[2]=0x25;cf[7]=0x40;cf[12]=1;
    put32(cf+128,0x2000);put32(cf+140,0x800001ff);
    WRITE(0x14,0x21);WRITE(0x18,read32(&p,0x18)|1);assert(read32(&p,0x18)==0xc011);
    assert(ahci_port_write(&p,&h,0,4,0xc00)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_port_write(&p,&h,4,4,1)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_port_write(&p,&h,12,4,1)==AHCI_ENGINE_UNSUPPORTED);
    assert(read32(&p,4)==0 && read32(&p,12)==0);
    WRITE(0x38,0x80000000);WRITE(0x38,0);assert(read32(&p,0x38)==0x80000000);
    for(unsigned i=0;i<5;i++)assert(read32(&p,0x38)==0x80000000 && read32(&p,0x10)==0);
    assert(m.data[0x2000]==0 && !irq.status);
    h.bus_master=false;assert(ahci_port_step(&p,&h).status==AHCI_ISSUE_WAIT);h.bus_master=true;
    assert(ahci_port_step(&p,&h).status==AHCI_ISSUE_COMPLETE);
    assert(!memcmp(m.data+0x2000,media,512));assert(read32(&p,0x38)==0);
    assert(m.data[0x7e4]==0 && m.data[0x7e5]==2);
    assert(read32(&p,0x18)==0xdf11); /* Actual completed slot 31 in CCS. */
    assert(read32(&p,0x10)==0x21 && ahci_interrupt_line(&irq,true,false));
    WRITE(0x10,1);assert(read32(&p,0x10)==0x20);WRITE(0x10,0x20);
    assert(read32(&p,0x10)==0 && irq.status==1);ahci_interrupt_ack_global(&irq,1);assert(!irq.status);
    /* Original driver's R+C assertion then ordinary deassertion through CI.
     * Neither command-register reads nor assertion transmission runs diagnostics. */
    memset(cf,0,144);cf[0]=0x27;cf[15]=4;
    put32(m.data+0x7e0,0x505);put32(m.data+0x7e4,0xabcdef01);
    uint64_t receiver_epoch=rx.generation,device_epoch=d.generation;
    WRITE(0x38,0x80000000);
    h.bus_master=false;assert(ahci_port_step(&p,&h).status==AHCI_ISSUE_WAIT);h.bus_master=true;
    assert(d.generation==device_epoch && rx.generation==receiver_epoch);
    cf[15]=0x84;
    struct ahci_receive before_control=rx;struct ata_device before_device=d;
    struct ahci_engine before_engine=e;
    assert(ahci_port_step(&p,&h).status==AHCI_ISSUE_CONTROL_STOP);
    assert(!memcmp(&rx,&before_control,sizeof rx) && !memcmp(&d,&before_device,sizeof d));
    assert(!memcmp(&e,&before_engine,sizeof e));cf[15]=4;
    assert(ahci_port_step(&p,&h).status==AHCI_ISSUE_CONTROL_TRANSMITTED);
    assert(d.phase==ATA_DEVICE_RESET_ASSERTED && !d.available && d.generation==device_epoch+1);
    assert(rx.generation==receiver_epoch+1 && e.issue.generation==rx.generation);
    assert(read32(&p,0x38)==0 && !(read32(&p,0x20)&0x80));
    assert(m.data[0x7e4]==1 && m.data[0x7e7]==0xab); /* No fabricated PRDBC DMA. */
    for(unsigned i=0;i<5;i++)assert(read32(&p,0x38)==0 && d.phase==ATA_DEVICE_RESET_ASSERTED);
    /* C on deassertion retires the slot before diagnostics. The engine must
     * still own that work and reject stop; a newer assertion cancels it. */
    struct ahci_engine c_engine=e;struct ahci_receive c_rx=rx;struct ata_device c_device=d;
    c_engine.issue.receiver=&c_rx;c_engine.device=&c_device;
    cf[15]=0;put32(m.data+0x7e0,0x405);
    assert(ahci_engine_issue(&c_engine,&h,0x80000000));
    assert(ahci_engine_step(&c_engine,&h).status==AHCI_ISSUE_CONTROL_TRANSMITTED);
    assert(c_engine.reset_pending && c_rx.slot==32 && !c_rx.ci && !(c_rx.tfd&0x80));
    assert(ahci_engine_control(&c_engine,&h,false,true)==AHCI_ENGINE_UNSUPPORTED);
    uint64_t cancelled_epoch=c_device.generation;
    cf[15]=4;put32(m.data+0x7e0,0x505);
    assert(ahci_engine_issue(&c_engine,&h,0x80000000));
    assert(ahci_engine_step(&c_engine,&h).status==AHCI_ISSUE_CONTROL_TRANSMITTED);
    assert(!c_engine.reset_pending && c_device.generation==cancelled_epoch+1);
    assert(c_device.phase==ATA_DEVICE_RESET_ASSERTED);
    assert(ahci_engine_reset_progress(&c_engine,&h,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_IDLE);
    /* Probe ordinary-command readiness in a separate cloned fixture, leaving
     * the original two-FIS sequence free of guest command-table rewrites. */
    struct ahci_receive held_rx=rx;struct ahci_issue held_issue=e.issue;
    struct ata_device held_device=d;held_issue.receiver=&held_rx;
    struct ahci_issue_gates held_gates={true,true,true,true,true};
    cf[1]=0x80;cf[2]=0x25;
    assert(ahci_issue_write(&held_issue,&held_gates,0x80000000));
    assert(ahci_issue_step(&held_issue,&held_gates,&held_device,&m).status==AHCI_ISSUE_WAIT);
    assert(held_device.phase==ATA_DEVICE_RESET_ASSERTED && held_rx.ci==0x80000000);
    assert(!rx.ci && d.phase==ATA_DEVICE_RESET_ASSERTED);
    cf[1]=0;cf[2]=0;
    cf[15]=0;put32(m.data+0x7e0,5);WRITE(0x38,0x80000000);
    assert(ahci_port_step(&p,&h).status==AHCI_ISSUE_CONTROL_TRANSMITTED);
    assert(d.phase==ATA_DEVICE_DIAGNOSTICS && !d.available && (read32(&p,0x20)&0x80));
    assert(read32(&p,0x38)==0x80000000 && rx.slot==31);
    assert(ahci_port_write(&p,&h,0x18,4,0x10)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_port_step(&p,&h).status==AHCI_ISSUE_WAIT);
    assert(e.reset_pending);
    assert(e.reset_receiver_generation==rx.generation && e.reset_device_generation==d.generation);
    uint64_t diagnostic_epoch=d.generation;
    d.generation++;
    assert(ahci_engine_reset_progress(&e,&h,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_STALE);
    assert(d.phase==ATA_DEVICE_DIAGNOSTICS && e.reset_pending);d.generation=diagnostic_epoch;
    rx.generation++;
    assert(ahci_engine_reset_progress(&e,&h,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_STALE);
    assert(d.phase==ATA_DEVICE_DIAGNOSTICS);rx.generation--;
    h.ahci_enabled=false;
    assert(ahci_engine_reset_progress(&e,&h,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_WAIT);
    assert(d.phase==ATA_DEVICE_DIAGNOSTICS);h.ahci_enabled=true;
    h.link_active=false;
    assert(ahci_engine_reset_progress(&e,&h,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_WAIT);
    assert(d.phase==ATA_DEVICE_DIAGNOSTICS);h.link_active=true;
    /* Independently cloned failing device: completed diagnostics are not the
     * same as passed diagnostics. No host DMA is performed by progress. */
    struct ahci_engine failed_engine=e;struct ahci_receive failed_rx=rx;
    struct ata_device failed_device=d;failed_device.disk.fd=-1;
    failed_engine.issue.receiver=&failed_rx;failed_engine.device=&failed_device;
    assert(ahci_engine_reset_progress(&failed_engine,&h,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_DIAGNOSED);
    assert(!failed_device.reset_result.passed && !failed_device.available);
    assert(ahci_engine_reset_progress(&failed_engine,&h,AHCI_RESET_INTERRUPT_ASSERTED)==AHCI_RESET_DELIVERED);
    assert(failed_rx.pending && failed_rx.fis[1]==0x40 && failed_rx.fis[2]==0 && failed_rx.fis[3]==0);
    assert(failed_device.phase==ATA_DEVICE_IDLE && !failed_device.available);
    assert(ahci_engine_reset_progress(&e,&h,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_DIAGNOSED);
    assert(read32(&p,0x38)==0x80000000 && d.phase==ATA_DEVICE_STATUS_PENDING && !d.available);
    before_control=rx;before_device=d;
    assert(ahci_engine_reset_progress(&e,&h,AHCI_RESET_INTERRUPT_UNKNOWN)==AHCI_RESET_NEEDS_INTERRUPT);
    assert(!memcmp(&rx,&before_control,sizeof rx) && !memcmp(&d,&before_device,sizeof d));
    rx.pio_active=true;
    assert(ahci_engine_reset_progress(&e,&h,AHCI_RESET_INTERRUPT_CLEAR)==AHCI_RESET_WAIT);
    assert(d.phase==ATA_DEVICE_STATUS_PENDING && e.reset_pending && !d.available);rx.pio_active=false;
    assert(ahci_engine_reset_progress(&e,&h,(enum ahci_reset_interrupt)99)==AHCI_RESET_STOP);
    assert(d.phase==ATA_DEVICE_STATUS_PENDING && e.reset_pending);
    /* Explicit fixture interrupt state, not an established SRST policy. Device
     * transmission is independent of bus-master enable, unlike host DMA. */
    h.bus_master=false;
    assert(ahci_engine_reset_progress(&e,&h,AHCI_RESET_INTERRUPT_CLEAR)==AHCI_RESET_DELIVERED);
    assert(!e.reset_pending && rx.pending && d.available);
    assert(ahci_engine_reset_progress(&e,&h,AHCI_RESET_INTERRUPT_CLEAR)==AHCI_RESET_IDLE);
    assert(ahci_port_receive(&p,&h)==AHCI_RECEIVE_DEFERRED);
    h.bus_master=true;
    assert(ahci_port_receive(&p,&h)==AHCI_RECEIVE_PUBLISHED);
    assert(read32(&p,0x38)==0 && read32(&p,0x20)==0x140 && read32(&p,0x24)==0x101);
    assert(!read32(&p,0x10) && d.available);
    assert(m.data[0x7e4]==0 && m.data[0x7e5]==0 && m.data[0x7e6]==0 && m.data[0x7e7]==0);
    /* Data I/O resumes only after real reset completion and publication. */
    cf[1]=0x80;cf[2]=0x25;cf[7]=0x40;cf[12]=1;
    put32(m.data+0x7e0,5|(1u<<16));put32(cf+128,0x2000);put32(cf+140,511);
    memset(m.data+0x2000,0,512);WRITE(0x38,0x80000000);
    assert(ahci_port_step(&p,&h).status==AHCI_ISSUE_COMPLETE);
    assert(!memcmp(m.data+0x2000,media,512));WRITE(0x10,1);ahci_interrupt_ack_global(&irq,1);
    /* IDENTIFY without an assigned device serial must retain command ownership,
     * not manufacture discovery success through the register adapter. */
    cf[2]=0xec;WRITE(0x38,0x80000000);
    uint8_t memory_before[0x4000];memcpy(memory_before,m.data,sizeof memory_before);
    assert(ahci_port_step(&p,&h).status==AHCI_ISSUE_STOP);
    assert(read32(&p,0x38)==0x80000000 && read32(&p,0x10)==0 && !irq.status);
    assert(!memcmp(memory_before,m.data,sizeof memory_before));
    /* Unsupported accesses and bits must not turn into successful no-ops. */
    struct ahci_receive saved=rx;struct ahci_engine saved_e=e;
    assert(ahci_port_write(&p,&h,0x18,4,0xc019)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_port_read(&p,0x28,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_port_read(&p,0x80,4).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_port_write(&p,&h,1,4,0)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_port_read(&p,0,2).status==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_port_write(&p,&h,0,8,0)==AHCI_ENGINE_UNSUPPORTED);
    assert(!memcmp(&rx,&saved,sizeof rx) && !memcmp(&e,&saved_e,sizeof e));
    uint32_t unrelated_status=0;irq.ports[0].status=&unrelated_status;
    assert(ahci_port_read(&p,0,4).status==AHCI_ENGINE_INVALID);
    assert(ahci_port_write(&p,&h,0x10,4,0xffffffff)==AHCI_ENGINE_INVALID);
    irq.ports[0].status=&rx.interrupt_status;
    struct ahci_port wrong={&e,&irq,1};assert(ahci_port_read(&wrong,0,4).status==AHCI_ENGINE_INVALID);
    WRITE(0x18,read32(&p,0x18)&~1u);WRITE(0x18,read32(&p,0x18)&~0x10u);
    assert(read32(&p,0x18)==0);
    /* A 32-bit-address HBA ignores upper writes and reads them as zero. */
    rx.address64=false;WRITE(4,9);WRITE(12,8);assert(!read32(&p,4) && !read32(&p,12));
    assert(read32(&p,0)==0x400 && read32(&p,8)==0x800);
    rx.generation++;assert(ahci_port_read(&p,0,4).status==AHCI_ENGINE_INVALID);
    free(m.data);fclose(f);puts("AHCI port register integration: real DMA, completion, IRQ and rejected accesses passed");
    return 0;
}
