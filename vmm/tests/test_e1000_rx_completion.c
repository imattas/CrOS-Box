#include "e1000_rx_completion.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t ram[8192],saved[8192],packet[1792];
static struct guest_memory mem={ram,sizeof ram};
static struct e1000_rx_ring ring;
static struct e1000_interrupt irq;
static struct e1000_rx_metadata meta;
static struct e1000_rx_notification config;
static unsigned rises,falls,start,expected_head;
static size_t expected_length;
static void line(void *ctx,bool high) {
    assert(ctx==&ring);
    if(!high){falls++;return;}
    rises++;
    assert(ring.head==expected_head);
    size_t off=0;
    for(unsigned i=0;off<expected_length;i++) {
        unsigned index=(start+i)%8;
        size_t n=expected_length-off;if(n>256)n=256;
        assert(!memcmp(ram+2048+index*512,packet+off,n));
        assert(ram[256+index*16+12]==(off+n==expected_length?3:1));
        assert((unsigned)(ram[264+index*16]|ram[265+index*16]<<8)==n);
        off+=n;
    }
}
static void setup(unsigned head,unsigned tail,size_t length,unsigned mask) {
    memset(ram,0,sizeof ram);rises=falls=0;
    ring=(struct e1000_rx_ring){256,128,256,(uint16_t)head,(uint16_t)tail};
    for(unsigned i=0;i<8;i++) {
        unsigned address=2048+i*512;
        ram[256+i*16]=(uint8_t)address;ram[257+i*16]=(uint8_t)(address>>8);
    }
    start=head;expected_length=length;expected_head=(head+(unsigned)((length+255)/256))%8;
    config=(struct e1000_rx_notification){0,0,0};
    assert(e1000_interrupt_init(&irq,mask,line,&ring));
}
static bool receive(size_t n) {
    return e1000_rx_complete(&mem,&ring,true,true,packet,n,&meta,&config,&irq);
}
static void reject(size_t n) {
    memcpy(saved,ram,sizeof ram);
    struct e1000_rx_ring before=ring;struct e1000_interrupt old=irq;
    unsigned old_rises=rises,old_falls=falls;
    assert(!receive(n));
    assert(!memcmp(saved,ram,sizeof ram) && !memcmp(&before,&ring,sizeof ring));
    assert(!memcmp(&old,&irq,sizeof irq) && rises==old_rises && falls==old_falls);
}
int main(void) {
    for(unsigned i=0;i<sizeof packet;i++)packet[i]=(uint8_t)(i*7);
    /* Every head/tail pair, threshold and feasible descriptor consumption.
     * Intermediate equality must not be lost when the batch finishes below it. */
    for(unsigned h=0;h<8;h++)for(unsigned t=0;t<8;t++)
    for(unsigned mode=0;mode<3;mode++)for(unsigned n=1;n<=7;n++) {
        unsigned available=(t+8-h)%8,threshold=8u>>(mode+1);
        setup(h,t,n*256,0x10090);config.rdmts=mode;
        if(n>available){reject(n*256);continue;}
        assert(receive(n*256));
        unsigned causes=0x80;
        if(available>threshold && available-n<=threshold)causes|=0x10;
        assert(irq.causes==causes && rises==1 && falls==0);
    }
    for(unsigned size=0;size<=4095;size++) {
        setup(0,7,64,0x10000);config.small_packet_size=size;
        assert(receive(64));
        assert(irq.causes==(size>=64?0x10080u:0x80u));
        assert(rises==(size>=64?1u:0u));
    }
    /* Masked causes survive; unmask observes published DMA. ICR acknowledges;
     * a later actual packet reasserts. Masking never discards pending work. */
    setup(6,3,64,0);assert(receive(64));assert(rises==0 && irq.causes==0x90);
    assert(e1000_interrupt_write(&irq,0xd0,4,0x80));assert(rises==1);
    assert(e1000_interrupt_write(&irq,0xd8,4,0x80));assert(falls==1 && irq.causes==0x90);
    assert(e1000_interrupt_write(&irq,0xd0,4,0x80));assert(rises==2);
    uint32_t cause=0;assert(e1000_interrupt_read(&irq,0xc0,4,&cause));
    assert(cause==0x90 && falls==2 && irq.causes==0);
    start=7;expected_head=0;assert(receive(64));assert(rises==3 && irq.causes==0x80);
    assert(e1000_interrupt_write(&irq,0xc0,4,0x80));assert(falls==3);
    start=0;expected_head=1;assert(receive(64));assert(rises==4);
    /* Failure is an explicit stop: never a timer, overrun or completion event. */
    setup(0,7,300,0x10090);
    config.rdtr=1;reject(300);config.rdtr=0x80000000;reject(300);config.rdtr=0;
    config.rdmts=3;reject(300);config.rdmts=0;
    config.small_packet_size=4096;reject(300);config.small_packet_size=0;
    irq.line=NULL;reject(300);irq.line=line;
    ram[272]=0xff;ram[273]=0xff;reject(300); /* second DMA outside RAM */
    setup(0,7,300,0x10090);ring.base=257;reject(300);ring.base=256;
    reject(0);reject(65536);
    assert(!e1000_rx_complete(&mem,&ring,false,true,packet,64,&meta,&config,&irq));
    assert(!e1000_rx_complete(&mem,&ring,true,false,packet,64,&meta,&config,&irq));
    assert(!e1000_rx_complete(&mem,&ring,true,true,packet,64,&meta,NULL,&irq));
    assert(!e1000_rx_complete(&mem,&ring,true,true,packet,64,&meta,&config,NULL));
    assert(rises==0 && irq.causes==0 && ring.head==0);
    puts("e1000 receive DMA completion/interrupt tests passed");return 0;
}
