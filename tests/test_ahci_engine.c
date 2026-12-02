#include "ahci_engine.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
int main(void){
    FILE *f=tmpfile();assert(f);uint8_t media[512];memset(media,0x6a,sizeof media);
    assert(fwrite(media,1,sizeof media,f)==sizeof media && !fflush(f));
    struct disk_backend disk={fileno(f),512,false};struct ata_device d;
    assert(ata_device_init(&d,&disk));
    assert(ata_device_control(&d,false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_control(&d,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&d,d.generation));
    struct guest_memory m={calloc(1,0x4000),0x4000};assert(m.data);
    struct ahci_receive p={.generation=4,.slot=32,.address64=true,.tfd=0x80};
    struct ahci_engine e={0};struct ahci_engine_host host={true,true,true};
    assert(ahci_engine_init(&e,&p,&m,&d,32));
    assert(!ahci_engine_init(&e,&p,&m,&d,32));
    assert(ahci_engine_base(&e,false,0x400));assert(ahci_engine_base(&e,true,0x800));
    assert(!ahci_engine_base(&e,false,0x401) && !ahci_engine_base(&e,true,0x801));
    assert(!ahci_engine_base(&e,true,0x4000) && p.fis_base==0x800 && p.command_list==0x400);
    assert(ahci_engine_control(&e,&host,true,false)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_engine_control(&e,&host,true,true)==AHCI_ENGINE_UNSUPPORTED);
    host.ahci_enabled=false;
    assert(ahci_engine_control(&e,&host,false,true)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_engine_view(&e).command==0);host.ahci_enabled=true;
    const uint8_t reset[20]={0x34,0,0x40,1,1,0,0,0,0,0,0,0,1};
    assert(ahci_engine_d2h(&e,reset,20)==AHCI_RECEIVE_ACCEPTED);
    assert(p.signature==0x101 && p.pending && p.tfd==0x80);
    assert(ahci_engine_d2h(&e,reset,20)==AHCI_RECEIVE_BUSY);
    uint8_t before[0x4000];memcpy(before,m.data,sizeof before);
    assert(ahci_engine_receive(&e,&host)==AHCI_RECEIVE_DEFERRED);
    for(unsigned n=0;n<10;n++)assert(ahci_engine_view(&e).command==0);
    assert(p.pending && !memcmp(before,m.data,sizeof before));
    assert(ahci_engine_base(&e,true,0x900)); /* FIFO is not an active DMA. */
    assert(ahci_engine_control(&e,&host,false,true)==AHCI_ENGINE_OK);
    assert(ahci_engine_view(&e).command==0x4010);
    assert(ahci_engine_control(&e,&host,true,true)==AHCI_ENGINE_UNSUPPORTED); /* Still busy/unready. */
    assert(!ahci_engine_base(&e,true,0xa00));
    host.ahci_enabled=false;assert(ahci_engine_receive(&e,&host)==AHCI_RECEIVE_DEFERRED);
    assert(p.pending && !memcmp(before,m.data,sizeof before));host.ahci_enabled=true;
    host.bus_master=false;assert(ahci_engine_receive(&e,&host)==AHCI_RECEIVE_DEFERRED);
    assert(p.pending && !memcmp(before,m.data,sizeof before));host.bus_master=true;
    assert(ahci_engine_receive(&e,&host)==AHCI_RECEIVE_PUBLISHED);
    assert(!memcmp(m.data+0x940,reset,20) && !memcmp(m.data+0x840,before+0x840,20));
    assert(ata_device_accept_reset(&d,d.generation));
    host.link_active=false;
    assert(ahci_engine_control(&e,&host,true,true)==AHCI_ENGINE_UNSUPPORTED);host.link_active=true;
    put32(m.data+0x400,5|(1u<<16));put32(m.data+0x408,0x1000);
    uint8_t *cf=m.data+0x1000;cf[0]=0x27;cf[1]=0x80;cf[2]=0x25;cf[7]=0x40;cf[12]=1;
    put32(cf+128,0x2000);put32(cf+140,511);
    assert(ahci_engine_control(&e,&host,true,true)==AHCI_ENGINE_OK);
    assert(ahci_engine_view(&e).command==0xc011);
    assert(!ahci_engine_base(&e,false,0xc00));
    assert(ahci_engine_control(&e,&host,true,false)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_engine_control(&e,&host,false,false)==AHCI_ENGINE_UNSUPPORTED);
    assert(ahci_engine_issue(&e,&host,1));
    host.ahci_enabled=false;assert(!ahci_engine_issue(&e,&host,2));
    assert(ahci_engine_step(&e,&host).status==AHCI_ISSUE_WAIT && p.ci==1);host.ahci_enabled=true;
    struct ahci_receive saved=p;struct ahci_engine saved_engine=e;
    p.slot=0;p.pending=true;p.running=true;
    assert(ahci_engine_control(&e,&host,false,true)==AHCI_ENGINE_UNSUPPORTED);
    assert(!memcmp(&e,&saved_engine,sizeof e) && p.pending && p.ci==1 && p.slot==0);
    p=saved;
    p.pio_active=true;
    assert(ahci_engine_control(&e,&host,false,true)==AHCI_ENGINE_UNSUPPORTED);
    assert(!memcmp(&e,&saved_engine,sizeof e) && p.pio_active && p.ci==1);p=saved;
    host.bus_master=false;assert(ahci_engine_step(&e,&host).status==AHCI_ISSUE_WAIT);host.bus_master=true;
    assert(ahci_engine_step(&e,&host).status==AHCI_ISSUE_COMPLETE);
    assert(!memcmp(m.data+0x2000,media,sizeof media));
    assert(ahci_engine_control(&e,&host,false,true)==AHCI_ENGINE_OK);
    assert(ahci_engine_view(&e).command==0x4010 && !p.ci);
    assert(ahci_engine_control(&e,&host,false,false)==AHCI_ENGINE_OK);
    p.tfd=0x80;assert(ahci_engine_d2h(&e,reset,20)==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_engine_control(&e,&host,false,true)==AHCI_ENGINE_OK);
    assert(ahci_engine_control(&e,&host,false,false)==AHCI_ENGINE_OK && p.pending);
    assert(ahci_engine_base(&e,true,0xa00));
    assert(ahci_engine_control(&e,&host,false,true)==AHCI_ENGINE_OK);
    assert(ahci_engine_receive(&e,&host)==AHCI_RECEIVE_PUBLISHED);
    assert(!memcmp(m.data+0xa40,reset,20));
    p.generation++;assert(ahci_engine_view(&e).status==AHCI_ENGINE_INVALID);
    struct ahci_receive p32={.generation=1,.slot=32,.tfd=0x40};struct ahci_engine e32={0};
    assert(ahci_engine_init(&e32,&p32,&m,&d,1));
    assert(ahci_engine_base(&e32,false,UINT64_C(0x100000400)));
    assert(ahci_engine_base(&e32,true,UINT64_C(0x200000800)));
    assert(ahci_engine_control(&e32,&host,false,true)==AHCI_ENGINE_OK);
    assert(ahci_engine_control(&e32,&host,true,true)==AHCI_ENGINE_OK);
    assert(ahci_engine_issue(&e32,&host,1));
    assert(ahci_engine_step(&e32,&host).status==AHCI_ISSUE_COMPLETE);
    assert(ahci_engine_control(&e32,&host,false,true)==AHCI_ENGINE_OK);
    assert(ahci_engine_control(&e32,&host,false,false)==AHCI_ENGINE_OK);
    assert(ahci_engine_base(&e32,true,UINT64_C(0x200000400)));
    assert(ahci_engine_control(&e32,&host,false,true)==AHCI_ENGINE_OK);
    memcpy(before,m.data,sizeof before);
    assert(ahci_engine_control(&e32,&host,true,true)==AHCI_ENGINE_UNSUPPORTED);
    assert(!memcmp(before,m.data,sizeof before) && ahci_engine_view(&e32).command==0x4010);
    free(m.data);fclose(f);puts("AHCI engine ownership: FIFO retention, guarded bases, pure reads and actual queued DMA passed");
    return 0;
}
