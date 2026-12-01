#include "e1000_loopback_peer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void put16(uint8_t *p,unsigned v){p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
static unsigned sum16(const uint8_t *p,unsigned n){unsigned s=0;while(n>1){s+=(p[0]<<8)|p[1];p+=2;n-=2;}return s+(n?p[0]<<8:0);}
static uint16_t csum(const uint8_t *p,unsigned n){unsigned s=sum16(p,n);while(s>>16)s=(s&65535)+(s>>16);return (uint16_t)~s;}
int main(void) {
    struct e1000_loopback q;struct e1000_loopback_peer p;
    const uint8_t mac[6]={2,0,0,0,0,1},ip[4]={192,0,2,1};
    assert(e1000_loopback_init(&q)&&e1000_loopback_peer_init(&p,&q,mac,ip));
    uint8_t arp[42]={0};memset(arp,0xff,6);arp[6]=2;arp[11]=2;put16(arp+12,0x806);put16(arp+14,1);put16(arp+16,0x800);arp[18]=6;arp[19]=4;put16(arp+20,1);arp[22]=2;arp[27]=2;arp[28]=192;arp[29]=0;arp[30]=2;arp[31]=2;memcpy(arp+32,arp+22,6);arp[38]=192;arp[39]=0;arp[40]=2;arp[41]=1;
    assert(e1000_loopback_peer_sink(&p,arp,sizeof arp)&&q.count==1);
    unsigned slot=q.head;assert(q.lengths[slot]==60&&q.packets[slot][21]==2&&q.packets[slot][31]==1);
    q.head=q.tail=q.count=0;
    uint8_t icmp[42]={0};memcpy(icmp,(uint8_t[]){2,0,0,0,0,0},6);memcpy(icmp+6,(uint8_t[]){2,0,0,0,0,1},6);put16(icmp+12,0x0800);
    icmp[14]=0x45;put16(icmp+16,28);icmp[22]=64;icmp[23]=1;memcpy(icmp+26,(uint8_t[]){192,0,2,2},4);memcpy(icmp+30,ip,4);put16(icmp+24,csum(icmp+14,20));icmp[34]=8;put16(icmp+36,1);put16(icmp+38,1);put16(icmp+40,csum(icmp+34,8));
    assert(e1000_loopback_peer_sink(&p,icmp,sizeof icmp)&&q.count==1);slot=q.head;assert(q.lengths[slot]==42&&q.packets[slot][34]==0);assert(!memcmp(q.packets[slot]+26,ip,4)&&!memcmp(q.packets[slot]+30,icmp+26,4));assert(csum(q.packets[slot]+14,20)==0&&csum(q.packets[slot]+34,8)==0);
    puts("e1000 loopback ARP peer response tests passed");return 0;
}
