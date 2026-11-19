#include "ahci_port.h"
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
    /* Unimplemented IDENTIFY must retain command ownership, not manufacture
     * discovery success through the register adapter. */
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
