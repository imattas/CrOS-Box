#include "ahci_pio.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void put32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(i*8));}
static void large_stream(void){
    struct guest_memory m={calloc(1,4096+33554432),4096+33554432};assert(m.data);
    struct ahci_prdt plan={calloc(65535,sizeof(struct ahci_prd)),65535,33554432};assert(plan.entries);
    for(unsigned i=0;i<65535;i++)plan.entries[i]=(struct ahci_prd){4096+(uint64_t)i*512,i==65534?1024:512,true,m.data+4096+i*512};
    struct ahci_receive p={.command_list=0,.fis_base=1024,.slot=0,.ci=1,.tfd=0x80};
    struct ahci_pio_stream stream={0};assert(!ahci_pio_stream_init(&stream,&p,&m,7,&plan));
    plan.entries[65534].memory++;
    assert(!ahci_pio_stream_init(&stream,&p,&m,0,&plan) && !stream.receiver);
    plan.entries[65534].memory--;
    assert(ahci_pio_stream_init(&stream,&p,&m,0,&plan));
    uint8_t block[512];memset(block,0x37,sizeof block);
    uint8_t setup[20]={0x5f,0x60,0x48};setup[17]=2;
    for(unsigned i=0;i<65536;i++){
        setup[15]=i==65535?0x40:0xc0;
        assert(ahci_pio_setup(&p,&m,0,true,setup,20)==AHCI_RECEIVE_PUBLISHED);
        if(i==0){
            struct ahci_pio_stream before=stream;
            p.generation++;
            assert(ahci_pio_stream_data(&stream,block,512)==AHCI_RECEIVE_REJECTED);
            p.generation--;
            assert(ahci_pio_stream_data(&stream,block,510)==AHCI_RECEIVE_UNSUPPORTED);
            assert(ahci_pio_stream_read(&stream,block,512)==AHCI_RECEIVE_UNSUPPORTED);
            assert(!memcmp(&stream,&before,sizeof before) && m.data[4096]==0);
        }
        assert(ahci_pio_stream_data(&stream,block,sizeof block)==AHCI_RECEIVE_PUBLISHED);
    }
    assert(stream.index==65535 && stream.offset==0 && p.transferred==33554432 && !p.ci);
    for(unsigned i=4096;i<m.size;i++)assert(m.data[i]==0x37);
    assert(p.interrupt_status==0x22);free(plan.entries);free(m.data);
}
static void output_stream(void){
    struct guest_memory m={calloc(1,4096),4096};assert(m.data);
    for(unsigned i=0;i<1024;i++)m.data[2048+i]=(uint8_t)i;
    struct ahci_prd entries[2]={{2048,256,true,m.data+2048},{2304,768,true,m.data+2304}};
    struct ahci_prdt plan={entries,2,1024};
    struct ahci_receive p={.command_list=0,.fis_base=1024,.slot=0,.ci=1,.tfd=0x80};
    struct ahci_pio_stream stream={0};assert(ahci_pio_stream_init(&stream,&p,&m,0,&plan));
    uint8_t setup[20]={0x5f,0,0x48};setup[15]=0xc0;setup[17]=2;
    uint8_t payload[1024]={0};
    assert(ahci_pio_setup(&p,&m,0,true,setup,20)==AHCI_RECEIVE_PUBLISHED);
    assert(ahci_pio_stream_data(&stream,payload,512)==AHCI_RECEIVE_UNSUPPORTED);
    assert(ahci_pio_stream_read(&stream,payload,512)==AHCI_RECEIVE_PUBLISHED);
    assert(p.ci==1 && p.tfd==0xc0 && p.interrupt_status==0x20 && p.transferred==512);
    setup[1]=0x40;
    assert(ahci_pio_setup(&p,&m,0,true,setup,20)==AHCI_RECEIVE_PUBLISHED);
    assert(ahci_pio_stream_read(&stream,payload+512,512)==AHCI_RECEIVE_PUBLISHED);
    assert(p.ci==1 && p.tfd==0xc0 && p.interrupt_status==0x22 && p.transferred==1024);
    assert(!memcmp(payload,m.data+2048,1024));
    uint8_t status[20]={0x34,0x40,0x40};
    assert(ahci_receive_d2h(&p,0,true,status,20)==AHCI_RECEIVE_ACCEPTED);
    assert(ahci_receive_publish(&p,&m,0,true)==AHCI_RECEIVE_PUBLISHED);
    uint32_t count;memcpy(&count,m.data+4,4);
    assert(count==1024 && !p.ci && p.interrupt_status==0x23);free(m.data);
}
int main(void) {
    struct guest_memory m={0};m.size=16384;m.data=calloc(1,m.size);assert(m.data);
    struct ahci_receive p={.command_list=0x400,.fis_base=0x1000,.ci=4,
        .slot=2,.tfd=0x80,.address64=true};
    uint8_t fis[20]={0x5f,0x60,0x48};fis[15]=0x40;fis[17]=2;
    uint8_t data[512];for(unsigned i=0;i<512;i++)data[i]=(uint8_t)(i^0xa5);
    put32(m.data+0x880,0x2000);put32(m.data+0x88c,0x800000ff);
    put32(m.data+0x890,0x3000);put32(m.data+0x89c,255);
    struct ahci_prdt plan={0};assert(ahci_prdt_build(&plan,&m,0x800,2,true));
    assert(ahci_pio_setup(&p,&m,0,true,fis,20)==AHCI_RECEIVE_PUBLISHED);
    assert(p.pio_active && p.ci==4 && p.tfd==0x48 && !p.interrupt_status);
    assert(!memcmp(m.data+0x1020,fis,20));
    assert(m.data[0x1040]==0); /* original libahci reads PIO results at +0x20 */
    struct ahci_receive before=p;
    assert(ahci_pio_data(&p,&m,0,&plan,data,510)==AHCI_RECEIVE_UNSUPPORTED);
    assert(!memcmp(&p,&before,sizeof(p)) && m.data[0x2000]==0);
    assert(ahci_pio_data(&p,&m,0,&plan,data,512)==AHCI_RECEIVE_PUBLISHED);
    assert(!memcmp(m.data+0x2000,data,256) && !memcmp(m.data+0x3000,data+256,256));
    assert(!p.pio_active && p.ci==0 && p.slot==32 && p.tfd==0x40);
    assert(p.transferred==512 && m.data[0x444]==0 && m.data[0x445]==2);
    assert(p.interrupt_status==0x22); /* PSS and completed IOC descriptor */

    /* Reset invalidation prevents late DMA and also releases PIO ownership. */
    p.ci=4;p.slot=2;p.tfd=0x80;p.transferred=0;p.interrupt_status=0;
    assert(ahci_pio_setup(&p,&m,0,true,fis,20)==AHCI_RECEIVE_PUBLISHED);
    uint8_t d2h[20]={0x34,0x40,0x40};
    assert(ahci_receive_d2h(&p,0,true,d2h,20)==AHCI_RECEIVE_BUSY);
    assert(ahci_receive_invalidate(&p,1));assert(!p.pio_active);
    memset(m.data+0x2000,0,256);
    assert(ahci_pio_data(&p,&m,0,&plan,data,512)==AHCI_RECEIVE_REJECTED);
    assert(m.data[0x2000]==0 && p.ci==4 && !p.interrupt_status);

    /* Invalid receive storage must not publish a setup or manufacture readiness. */
    p.fis_base=0x1001;before=p;
    assert(ahci_pio_setup(&p,&m,1,true,fis,20)==AHCI_RECEIVE_DMA_FAULT);
    assert(!memcmp(&p,&before,sizeof(p)));p.fis_base=0x1000;
    assert(ahci_pio_setup(&p,&m,1,false,fis,20)==AHCI_RECEIVE_UNSUPPORTED);
    fis[1]=0x40;
    assert(ahci_pio_setup(&p,&m,1,true,fis,20)==AHCI_RECEIVE_UNSUPPORTED);
    fis[1]=0x20; /* polling/no I: data still completes, no PSS */
    assert(ahci_pio_setup(&p,&m,1,true,fis,20)==AHCI_RECEIVE_PUBLISHED);
    plan.entries[1].memory=m.data+0x3001;
    before=p;
    assert(ahci_pio_data(&p,&m,1,&plan,data,512)==AHCI_RECEIVE_DMA_FAULT);
    assert(!memcmp(&p,&before,sizeof(p)) && m.data[0x2000]==0);
    plan.entries[1].memory=m.data+0x3000;
    plan.entries[1].address=0x1000;plan.entries[1].memory=m.data+0x1000;
    assert(ahci_pio_data(&p,&m,1,&plan,data,512)==AHCI_RECEIVE_UNSUPPORTED);
    assert(m.data[0x2000]==0 && p.pio_active && p.ci==4);
    plan.entries[1].address=0x3000;plan.entries[1].memory=m.data+0x3000;
    plan.entries[0].interrupt=false;
    assert(ahci_pio_data(&p,&m,1,&plan,data,512)==AHCI_RECEIVE_PUBLISHED);
    assert(p.interrupt_status==0 && p.ci==0);

    /* Setup must not overwrite its own command list even before data arrives. */
    p.ci=4;p.slot=2;p.tfd=0x80;p.fis_base=0x400;before=p;
    uint8_t header_copy[1024];memcpy(header_copy,m.data+0x400,1024);
    assert(ahci_pio_setup(&p,&m,1,true,fis,20)==AHCI_RECEIVE_UNSUPPORTED);
    assert(!memcmp(&p,&before,sizeof(p)) && !memcmp(header_copy,m.data+0x400,1024));

    /* Two PIO blocks in one command retain CI until final E_Status, and advance
     * through the PRDT instead of overwriting the first block. */
    p.fis_base=0x1000;p.transferred=0;p.interrupt_status=0;
    plan.entries[0].interrupt=true;fis[1]=0x60;fis[17]=1;fis[15]=0x80;
    assert(ahci_pio_setup(&p,&m,1,true,fis,20)==AHCI_RECEIVE_PUBLISHED);
    assert(ahci_pio_data(&p,&m,1,&plan,data,256)==AHCI_RECEIVE_PUBLISHED);
    assert(p.ci==4 && p.slot==2 && p.transferred==256 && p.tfd==0x80);
    assert(p.interrupt_status==0x22);p.interrupt_status=0;
    fis[15]=0x40;
    assert(ahci_pio_setup(&p,&m,1,true,fis,20)==AHCI_RECEIVE_PUBLISHED);
    assert(ahci_pio_data(&p,&m,1,&plan,data+256,256)==AHCI_RECEIVE_PUBLISHED);
    assert(p.ci==0 && p.transferred==512 && p.interrupt_status==2);
    assert(!memcmp(m.data+0x2000,data,256) && !memcmp(m.data+0x3000,data+256,256));
    p.ci=4;p.slot=2;p.tfd=0x80;before=p;
    uint8_t invalid[20];
    const unsigned positions[]={11,14,18,19,2,15,16,17};
    const uint8_t values[]={1,1,1,1,0x49,0x41,1,0};
    for(unsigned i=0;i<sizeof(positions)/sizeof(*positions);i++) {
        memcpy(invalid,fis,20);invalid[positions[i]]=values[i];
        assert(ahci_pio_setup(&p,&m,1,true,invalid,20)==AHCI_RECEIVE_UNSUPPORTED);
        assert(!memcmp(&p,&before,sizeof(p)));
    }
    ahci_prdt_release(&plan);free(m.data);large_stream();output_stream();
    puts("AHCI PIO setup, scatter DMA, completion and cancellation tests passed");return 0;
}
