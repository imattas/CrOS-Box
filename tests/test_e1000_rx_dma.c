#include "e1000_rx_dma.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t ram[16384],saved[16384],packet[600];
static void address(unsigned i,uint64_t a) {
    for(unsigned b=0;b<8;b++)ram[256+i*16+b]=(uint8_t)(a>>(8*b));
}
static unsigned word(unsigned a) {return ram[a]|((unsigned)ram[a+1]<<8);}
static void setup(void) {
    memset(ram,0,sizeof ram);
    for(unsigned i=0;i<8;i++)address(i,4097+i*512); /* unaligned valid buffers */
}
static void reject(struct guest_memory *m,struct e1000_rx_ring *r,bool en,bool bm,
                   const uint8_t *p,size_t n,const struct e1000_rx_metadata *meta) {
    memcpy(saved,ram,sizeof ram);struct e1000_rx_ring before=*r;
    assert(!e1000_rx_dma(m,r,en,bm,p,n,meta));
    assert(!memcmp(saved,ram,sizeof ram) && !memcmp(&before,r,sizeof before));
}
int main(void) {
    for(unsigned i=0;i<sizeof packet;i++)packet[i]=(uint8_t)i;
    struct guest_memory m={ram,sizeof ram};
    struct e1000_rx_ring r={256,128,256,6,2};
    struct e1000_rx_metadata meta={0xabcd,0x8123,0x0c,0};
    setup();
    assert(e1000_rx_dma(&m,&r,true,true,packet,sizeof packet,&meta));
    assert(r.head==1 && r.tail==2);
    assert(!memcmp(ram+4097+6*512,packet,256));
    assert(!memcmp(ram+4097+7*512,packet+256,256));
    assert(!memcmp(ram+4097,packet+512,88));
    assert(word(256+6*16+8)==256 && word(256+7*16+8)==256 && word(264)==88);
    assert(word(256+6*16+10)==0xabcd);
    assert(ram[256+6*16+12]==1 && ram[256+7*16+12]==1);
    assert(ram[268]==0x0f && word(270)==0x8123 && ram[269]==0);
    assert(ram[256+1*16+12]==0); /* exclusive tail and unused work untouched */
    setup();r.head=0;r.tail=1;meta=(struct e1000_rx_metadata){0x1234,0,4,0};
    assert(e1000_rx_dma(&m,&r,true,true,packet,256,&meta));
    assert(r.head==r.tail && word(264)==256 && ram[268]==7 && word(270)==0);
    reject(&m,&r,true,true,packet,1,&meta);
    setup();r.head=0;r.tail=2;
    reject(&m,&r,true,true,packet,600,&meta); /* only two buffers available */
    reject(&m,&r,false,true,packet,1,&meta);reject(&m,&r,true,false,packet,1,&meta);
    reject(&m,&r,true,true,NULL,1,&meta);reject(&m,&r,true,true,packet,0,&meta);
    reject(&m,&r,true,true,packet,65536,&meta);
    reject(&m,&r,true,true,ram+8000,1,&meta);
    meta.status=1;reject(&m,&r,true,true,packet,1,&meta);meta.status=4;
    meta.errors=8;reject(&m,&r,true,true,packet,1,&meta);meta.errors=0;
    meta.errors=0x40;reject(&m,&r,true,true,packet,1,&meta);
    meta.errors=0x20;reject(&m,&r,true,true,packet,1,&meta);meta.errors=0;
    meta.vlan_tci=1;reject(&m,&r,true,true,packet,1,&meta);meta.vlan_tci=0;
    r.base=257;reject(&m,&r,true,true,packet,1,&meta);r.base=256;
    r.bytes=129;reject(&m,&r,true,true,packet,1,&meta);r.bytes=128;
    r.buffer_size=255;reject(&m,&r,true,true,packet,1,&meta);r.buffer_size=256;
    r.head=8;reject(&m,&r,true,true,packet,1,&meta);r.head=0;
    r.tail=8;reject(&m,&r,true,true,packet,1,&meta);r.tail=2;
    address(1,UINT64_MAX-3);reject(&m,&r,true,true,packet,300,&meta);
    address(1,sizeof ram-40);reject(&m,&r,true,true,packet,300,&meta);
    address(1,256);reject(&m,&r,true,true,packet,300,&meta);
    address(1,4098);reject(&m,&r,true,true,packet,300,&meta);
    address(1,0);reject(&m,&r,true,true,packet,300,&meta);
    setup();ram[268]=1;reject(&m,&r,true,true,packet,1,&meta);
    setup();r.base=UINT64_MAX-15;reject(&m,&r,true,true,packet,1,&meta);r.base=256;
    /* All documented decoded buffer sizes, and final byte of RAM. */
    const unsigned sizes[]={256,512,1024,2048,4096,8192,16384};
    for(unsigned i=0;i<7;i++) {
        setup();r.head=0;r.tail=1;r.buffer_size=sizes[i];address(0,sizeof ram-1);
        assert(e1000_rx_dma(&m,&r,true,true,packet,1,&meta));
        assert(ram[sizeof ram-1]==packet[0] && r.head==1);
    }
    assert(!e1000_rx_dma(NULL,&r,true,true,packet,1,&meta));
    assert(!e1000_rx_dma(&m,NULL,true,true,packet,1,&meta));
    assert(!e1000_rx_dma(&m,&r,true,true,packet,1,NULL));
    setup();r.head=0;r.tail=1;r.buffer_size=256;
    meta=(struct e1000_rx_metadata){0x4321,0,0x60,0x60};
    assert(e1000_rx_dma(&m,&r,true,true,packet,1,&meta));
    assert(ram[268]==0x63 && ram[269]==0x60 && word(266)==0x4321);
    /* Reset-style empty ring owns no descriptors; reposting makes one usable. */
    setup();r.head=r.tail=0;reject(&m,&r,true,true,packet,1,&meta);
    r.tail=1;assert(e1000_rx_dma(&m,&r,true,true,packet,1,&meta));
    puts("E1000 receive DMA: real scatter writes, wrap, descriptor metadata, gates and atomic rejection passed");
}
