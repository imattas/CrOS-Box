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
int main(void){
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
    free(m.data);fclose(f);puts("AHCI issue: W1S, round-robin reads, execution gates, explicit stop and stale-work checks passed");
    return 0;
}
