#include "e1000_tx_completion.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct sink { unsigned calls; size_t n; bool accept; };
static bool send(void *ctx,const uint8_t *p,size_t n) { (void)p;struct sink *s=ctx;s->calls++;s->n=n;return s->accept; }
static void irq(void *ctx,bool level) { *(bool *)ctx=level; }
int main(void) {
    uint8_t ram[2048]={0},packet[4]={1,2,3,4};struct guest_memory m={ram,sizeof(ram)};
    struct e1000_tx_ring r={0x100,32,0,1};memcpy(ram+0x200,packet,4);
    uint64_t address=0x200;uint16_t length=4;memcpy(ram+0x100,&address,8);memcpy(ram+0x108,&length,2);ram[0x10b]=1;
    bool line=false;struct e1000_interrupt intr;assert(e1000_interrupt_init(&intr,3,irq,&line));struct sink s={.accept=true};
    assert(e1000_tx_complete(&m,&r,true,true,send,&s,&intr));assert(s.calls==1&&s.n==4&&r.head==1&&intr.causes==3&&line);
    assert(e1000_interrupt_read(&intr,0xc0,4,(uint32_t[1]){0}));assert(!line);
    r.head=0;r.tail=1;ram[0x10c]=0;s.accept=false;assert(!e1000_tx_complete(&m,&r,true,true,send,&s,&intr));assert(r.head==0&&intr.causes==0);
    puts("e1000 transmit completion and TXDW/TXQE interrupt tests passed");return 0;
}
