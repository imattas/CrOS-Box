#include "ahci_issue.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static void command(struct guest_memory *m,unsigned slot){
    uint32_t table=0x1000+slot*256,data=0x3000+slot*512;
    uint8_t *h=m->data+0x400+slot*32,*f=m->data+table;
    put32(h,5|(1u<<16));put32(h+8,table);
    f[0]=0x27;f[1]=0x80;f[2]=0x25;f[4]=(uint8_t)slot;f[7]=0x40;f[12]=1;
    put32(f+128,data);put32(f+140,511);
}
static void verify28(void){
    FILE *file=tmpfile();assert(file);uint8_t sector[512];memset(sector,0x6b,sizeof sector);
    for(unsigned i=0;i<256;i++)assert(fwrite(sector,1,sizeof sector,file)==sizeof sector);
    assert(!fflush(file));
    struct disk_backend disk={fileno(file),256*512,false};struct ata_device d;
    assert(ata_device_init(&d,&disk));
    assert(ata_device_control(&d,false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_control(&d,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&d,d.generation) && ata_device_accept_reset(&d,d.generation));
    struct guest_memory m={calloc(1,0x5000),0x5000};assert(m.data);
    /* Normal output is ACS-3 7.32.4/table 202. Exercise real queued FIS
     * dispatch, nonzero N/A FEATURE, ignored nIEN, and count 00h = 256. */
    for(unsigned scenario=0;scenario<12;scenario++){
        memset(m.data,0,0x5000);command(&m,0);
        uint8_t *h=m.data+0x400,*fis=m.data+0x1000;
        put32(h,5);put32(h+4,0xdeadbeef);
        fis[2]=0x40;fis[3]=0xa5;fis[12]=scenario==1?0:1;fis[15]=2;
        memset(m.data+0x3000,0xac,512);
        struct ata_device device=d;
        enum ahci_dma_read_status expected=AHCI_DMA_READ_COMPLETE;
        if(scenario==2){fis[4]=255;fis[12]=2;expected=AHCI_DMA_READ_BACKEND_ERROR;}
        if(scenario==3){fis[7]=0x41;expected=AHCI_DMA_READ_BACKEND_ERROR;}
        if(scenario==4){device.disk.fd=-1;expected=AHCI_DMA_READ_BACKEND_ERROR;}
        if(scenario==5){fis[8]=1;expected=AHCI_DMA_READ_UNSUPPORTED;}
        if(scenario==6){fis[13]=1;expected=AHCI_DMA_READ_UNSUPPORTED;}
        if(scenario==7){fis[11]=1;expected=AHCI_DMA_READ_UNSUPPORTED;}
        if(scenario==8){put32(h,5|(1u<<16));expected=AHCI_DMA_READ_UNSUPPORTED;}
        if(scenario==9){put32(h,5|0x40);expected=AHCI_DMA_READ_UNSUPPORTED;}
        if(scenario==10){fis[7]=0;expected=AHCI_DMA_READ_UNSUPPORTED;}
        if(scenario==11){fis[12]=0;device.disk.size=255*512;expected=AHCI_DMA_READ_BACKEND_ERROR;}
        struct ahci_receive p={.slot=32,.command_list=0x400,.fis_base=0x800,.address64=true,.tfd=0x40};
        struct ahci_issue q={0};assert(ahci_issue_init(&q,&p,1));
        struct ahci_issue_gates gates={true,true,true,true,true};
        assert(ahci_issue_write(&q,&gates,1));
        struct ahci_receive saved=p;struct ata_device saved_device=device;
        uint8_t before[0x5000];memcpy(before,m.data,sizeof before);
        struct ahci_issue_result result=ahci_issue_step(&q,&gates,&device,&m);
        assert(result.dispatch==expected && result.slot==0);
        assert(!memcmp(&saved_device,&device,sizeof device));
        if(expected==AHCI_DMA_READ_COMPLETE){
            assert(result.status==AHCI_ISSUE_COMPLETE && !p.ci && p.slot==32);
            assert(p.tfd==0x40 && p.interrupt_status==1 && !p.fatal_taskfile);
            uint8_t normal[20]={0x34,0x40,0x40};
            assert(!memcmp(m.data+0x840,normal,sizeof normal));
            memset(before+0x404,0,4);memcpy(before+0x840,normal,sizeof normal);
            assert(!memcmp(before,m.data,sizeof before)); /* No host data transfer. */
        }else{
            assert(result.status==AHCI_ISSUE_STOP && !memcmp(&saved,&p,sizeof p));
            assert(!memcmp(before,m.data,sizeof before));
        }
    }
    free(m.data);fclose(file);
}
int main(void){
    verify28();
    FILE *f=tmpfile();assert(f);uint8_t media[2048];
    for(unsigned i=0;i<sizeof media;i++)media[i]=(uint8_t)(i/512+0x31);
    assert(fwrite(media,1,sizeof media,f)==sizeof media && !fflush(f));
    struct disk_backend disk={fileno(f),sizeof media,false};struct ata_device d;
    assert(ata_device_init(&d,&disk));
    assert(ata_device_control(&d,false,4)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_control(&d,false,0)==ATA_DEVICE_CONTROL_ACCEPTED);
    assert(ata_device_run_diagnostics(&d,d.generation));assert(ata_device_accept_reset(&d,d.generation));
    struct guest_memory m={calloc(1,0x5000),0x5000};assert(m.data);
    for(unsigned slot=0;slot<4;slot++)command(&m,slot);
    struct ahci_receive p={.generation=9,.slot=32,.command_list=0x400,.fis_base=0x800,
        .address64=true,.tfd=0x40};
    struct ahci_issue q={0};assert(ahci_issue_init(&q,&p,4));
    struct ahci_issue_gates gates={true,true,true,true,true};
    assert(ahci_issue_write(&q,&gates,5));assert(ahci_issue_write(&q,&gates,4));
    assert(ahci_issue_write(&q,&gates,0) && p.ci==5 && q.cursor==3);
    uint8_t before[0x5000];memcpy(before,m.data,sizeof before);
    for(unsigned gate=0;gate<5;gate++){
        struct ahci_issue_gates held=gates;
        if(gate==0)held.ahci_enabled=false;if(gate==1)held.start=false;
        if(gate==2)held.receive=false;if(gate==3)held.link_active=false;if(gate==4)held.bus_master=false;
        assert(ahci_issue_step(&q,&held,&d,&m).status==AHCI_ISSUE_WAIT);
        assert(p.ci==5 && p.slot==32 && q.cursor==3 && !memcmp(before,m.data,sizeof before));
    }
    for(unsigned gate=0;gate<7;gate++){
        struct ahci_receive original=p;struct ata_device device=d;
        if(gate==0)p.pending=true;if(gate==1)p.pio_active=true;
        if(gate==2)p.tfd|=0x80;if(gate==3)p.tfd|=8;if(gate==4)p.slot=0;
        if(gate==5)d.available=false;if(gate==6)d.phase=ATA_DEVICE_DIAGNOSTICS;
        struct ahci_receive held=p;
        assert(ahci_issue_step(&q,&gates,&d,&m).status==AHCI_ISSUE_WAIT);
        assert(!memcmp(&p,&held,sizeof p) && !memcmp(before,m.data,sizeof before) && q.cursor==3);
        p=original;d=device;
    }
    struct ahci_issue_result r=ahci_issue_step(&q,&gates,&d,&m);
    assert(r.status==AHCI_ISSUE_COMPLETE && r.slot==0 && p.ci==4 && q.current_slot==0);
    assert(!memcmp(m.data+0x3000,media,512));
    assert(ahci_issue_write(&q,&gates,1)); /* Refilled slot 0 must not starve slot 2. */
    r=ahci_issue_step(&q,&gates,&d,&m);
    assert(r.status==AHCI_ISSUE_COMPLETE && r.slot==2 && p.ci==1);
    assert(!memcmp(m.data+0x3400,media+1024,512));
    r=ahci_issue_step(&q,&gates,&d,&m);assert(r.status==AHCI_ISSUE_COMPLETE && r.slot==0 && !p.ci);
    assert(ahci_issue_step(&q,&gates,&d,&m).status==AHCI_ISSUE_IDLE);
    assert(!ahci_issue_write(&q,&gates,16));
    gates.start=false;assert(!ahci_issue_write(&q,&gates,1));gates.start=true;
    assert(ahci_issue_write(&q,&gates,8));m.data[0x1302]=0x35;
    memcpy(before,m.data,sizeof before);
    r=ahci_issue_step(&q,&gates,&d,&m);
    assert(r.status==AHCI_ISSUE_STOP && r.slot==3 && r.dispatch==AHCI_DMA_READ_UNSUPPORTED);
    assert(p.ci==8 && p.slot==32 && !memcmp(before,m.data,sizeof before));
    struct ata_device saved=d;uint32_t causes=p.interrupt_status,tf=p.tfd;
    p.pending=true;assert(!ahci_issue_quiesced_stop(&q) && p.ci==8);p.pending=false;
    assert(ahci_issue_quiesced_stop(&q) && !p.ci && p.generation==10 && q.cursor==3);
    assert(p.tfd==tf && p.interrupt_status==causes && !memcmp(&saved,&d,sizeof d));
    p.generation++;
    assert(ahci_issue_step(&q,&gates,&d,&m).status==AHCI_ISSUE_STALE);
    assert(!ahci_issue_write(&q,&gates,1) && !ahci_issue_quiesced_stop(&q));
    struct ahci_receive p32=p;struct ahci_issue q32={0};
    assert(!ahci_issue_init(&q32,&p32,0) && !ahci_issue_init(&q32,&p32,33));
    assert(ahci_issue_init(&q32,&p32,32) && !ahci_issue_init(&q32,&p32,32));
    memcpy(m.data+0x400+31*32,m.data+0x400,32);
    assert(ahci_issue_write(&q32,&gates,0x80000001u));
    r=ahci_issue_step(&q32,&gates,&d,&m);assert(r.status==AHCI_ISSUE_COMPLETE && r.slot==0);
    r=ahci_issue_step(&q32,&gates,&d,&m);assert(r.status==AHCI_ISSUE_COMPLETE && r.slot==31 && !p32.ci);
    assert(q32.current_slot==31);
    assert(ahci_issue_quiesced_stop(&q32) && q32.current_slot==0);
    struct ahci_receive p1=p32;struct ahci_issue q1={0};assert(ahci_issue_init(&q1,&p1,1));
    assert(ahci_issue_write(&q1,&gates,1));
    r=ahci_issue_step(&q1,&gates,&d,&m);assert(r.status==AHCI_ISSUE_COMPLETE && r.slot==0);
    assert(ahci_issue_write(&q1,&gates,1));p1.generation=q1.generation=UINT64_MAX;
    assert(!ahci_issue_quiesced_stop(&q1) && p1.ci==1 && p1.generation==UINT64_MAX);
    free(m.data);fclose(f);puts("AHCI issue: READ VERIFY 28, W1S, round-robin reads, execution gates, explicit stop and stale-work checks passed");
    return 0;
}
