#include "e1000_loopback_peer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void put16(uint8_t *p,unsigned v){p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
int main(void) {
    struct e1000_loopback q;struct e1000_loopback_peer p;
    const uint8_t mac[6]={2,0,0,0,0,1},ip[4]={192,0,2,1};
    assert(e1000_loopback_init(&q)&&e1000_loopback_peer_init(&p,&q,mac,ip));
    uint8_t arp[42]={0};memset(arp,0xff,6);arp[6]=2;arp[11]=2;put16(arp+12,0x806);put16(arp+14,1);put16(arp+16,0x800);arp[18]=6;arp[19]=4;put16(arp+20,1);arp[22]=2;arp[27]=2;arp[28]=192;arp[29]=0;arp[30]=2;arp[31]=2;memcpy(arp+32,arp+22,6);arp[38]=192;arp[39]=0;arp[40]=2;arp[41]=1;
    assert(e1000_loopback_peer_sink(&p,arp,sizeof arp)&&q.count==1);
    unsigned slot=q.head;assert(q.lengths[slot]==60&&q.packets[slot][21]==2&&q.packets[slot][31]==1);
    puts("e1000 loopback ARP peer response tests passed");return 0;
}
