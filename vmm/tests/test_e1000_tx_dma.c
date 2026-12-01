#include "e1000_tx_dma.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct sink { unsigned calls; size_t length; uint8_t packet[128]; bool accept; };
static bool deliver(void *ctx,const uint8_t *p,size_t n) {
    struct sink *s=ctx; s->calls++; s->length=n; if(n<=sizeof(s->packet))memcpy(s->packet,p,n);
    return s->accept;
}
static void desc(uint8_t *p,uint64_t a,uint16_t n,uint8_t cmd) {
    memcpy(p,&a,8); memcpy(p+8,&n,2); p[10]=0;p[11]=cmd;p[12]=0;p[13]=0;p[14]=p[15]=0;
}
int main(void) {
    uint8_t ram[4096]={0}; struct guest_memory m={ram,sizeof(ram)};
    struct e1000_tx_ring r={0x100,48,0,2}; struct sink s={.accept=true};
    const uint8_t a[]={1,2,3},b[]={4,5,6,7}; memcpy(ram+0x300,a,sizeof(a));memcpy(ram+0x340,b,sizeof(b));
    desc(ram+0x100,0x300,sizeof(a),0); desc(ram+0x110,0x340,sizeof(b),0x8b);
    assert(e1000_tx_dma(&m,&r,true,true,deliver,&s));
    assert(s.calls==1 && s.length==7 && !memcmp(s.packet,"\1\2\3\4\5\6\7",7));
    assert(r.head==2 && (ram[0x10c]&1) && (ram[0x11c]&1));

    r.head=0;r.tail=1;memset(ram+0x10c,0,1);s.calls=0;s.accept=false;
    assert(!e1000_tx_dma(&m,&r,true,true,deliver,&s) && r.head==0 && !(ram[0x10c]&1));
    s.accept=true;desc(ram+0x100,0x300,sizeof(a),0); /* missing EOP */
    assert(!e1000_tx_dma(&m,&r,true,true,deliver,&s) && r.head==0);
    desc(ram+0x100,0xffc,8,1); /* out of RAM */
    assert(!e1000_tx_dma(&m,&r,true,true,deliver,&s) && r.head==0);
    puts("e1000 transmit DMA packet assembly, acceptance and rejection tests passed");
    return 0;
}
