#include "e1000_loopback.h"
#include "e1000_tx_completion.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static bool line_level;
static void line(void *ctx,bool level) {(void)ctx;line_level=level;}
static void desc(uint8_t *d,uint64_t a,uint16_t n) {memcpy(d,&a,8);memcpy(d+8,&n,2);d[10]=0;d[11]=1;d[12]=0;}
int main(void) {
    uint8_t ram[16384]={0};struct guest_memory m={ram,sizeof(ram)};
    struct e1000_loopback l;assert(e1000_loopback_init(&l));
    struct e1000_interrupt txirq,rxirq;assert(e1000_interrupt_init(&txirq,3,line,&line_level));assert(e1000_interrupt_init(&rxirq,0x90,line,&line_level));
    struct e1000_tx_ring tx={0x100,32,0,1};const uint8_t p[]={0xaa,0xbb,0xcc,0xdd};memcpy(ram+0x400,p,sizeof(p));desc(ram+0x100,0x400,4);
    assert(e1000_tx_dma(&m,&tx,true,true,e1000_loopback_sink,&l));assert(l.count==1&&tx.head==1);
    assert(e1000_interrupt_event(&txirq,3));
    struct e1000_rx_ring rx={0x200,128,256,0,1};uint64_t dst=0x800;memcpy(ram+0x200,&dst,8);
    struct e1000_rx_notification cfg={0,0,0};assert(e1000_loopback_receive(&l,&m,&rx,true,true,&cfg,&rxirq));
    assert(l.count==0&&rx.head==1&&(!memcmp(ram+0x800,p,4))&&(ram[0x20c]&3)==3);
    assert(!e1000_loopback_receive(&l,&m,&rx,true,true,&cfg,&rxirq));
    assert(e1000_loopback_sink(&l,p,sizeof(p)));rx.base=0x210; /* misaligned: retain queue on RX failure */
    assert(!e1000_loopback_receive(&l,&m,&rx,true,true,&cfg,&rxirq)&&l.count==1);
    assert(e1000_loopback_sink(&l,p,sizeof(p)));assert(e1000_loopback_sink(&l,p,sizeof(p)));assert(e1000_loopback_sink(&l,p,sizeof(p)));assert(!e1000_loopback_sink(&l,p,sizeof(p)));
    puts("e1000 bounded loopback TX-to-RX packet and failure-preservation tests passed");return 0;
}
