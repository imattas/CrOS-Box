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
    unsigned slot=q.head;assert(q.lengths[slot]==64&&q.packets[slot][21]==2&&q.packets[slot][31]==1);
    q.head=q.tail=q.count=0;
    uint8_t icmp[42]={0};memcpy(icmp,(uint8_t[]){2,0,0,0,0,0},6);memcpy(icmp+6,(uint8_t[]){2,0,0,0,0,1},6);put16(icmp+12,0x0800);
    icmp[14]=0x45;put16(icmp+16,28);icmp[22]=64;icmp[23]=1;memcpy(icmp+26,(uint8_t[]){192,0,2,2},4);memcpy(icmp+30,ip,4);put16(icmp+24,csum(icmp+14,20));icmp[34]=8;put16(icmp+36,1);put16(icmp+38,1);put16(icmp+40,csum(icmp+34,8));
    assert(e1000_loopback_peer_sink(&p,icmp,sizeof icmp)&&q.count==1);slot=q.head;assert(q.lengths[slot]==64&&q.packets[slot][34]==0);assert(!memcmp(q.packets[slot]+26,ip,4)&&!memcmp(q.packets[slot]+30,icmp+26,4));assert(csum(q.packets[slot]+14,20)==0&&csum(q.packets[slot]+34,8)==0);
    q.head=q.tail=q.count=0;
    uint8_t dh[342]={0};memset(dh,0xff,6);memcpy(dh+6,(uint8_t[]){2,0,0,0,0,0},6);put16(dh+12,0x0800);dh[14]=0x45;put16(dh+16,308);dh[22]=64;dh[23]=17;memcpy(dh+26,(uint8_t[]){0,0,0,0},4);memcpy(dh+30,(uint8_t[]){255,255,255,255},4);put16(dh+34,68);put16(dh+36,67);put16(dh+38,300);uint8_t *d=dh+42;d[0]=1;d[1]=1;d[2]=6;d[4]=0x12;d[5]=0x34;memcpy(d+28,dh+6,6);d[236]=0x63;d[237]=0x82;d[238]=0x53;d[239]=0x63;d[240]=53;d[241]=1;d[242]=1;d[243]=255;put16(dh+24,csum(dh+14,20));
    assert(e1000_loopback_peer_sink(&p,dh,sizeof dh)&&q.count==1&&p.dhcp_replies==1);slot=q.head;assert(q.lengths[slot]==342&&q.packets[slot][42]==2&&memcmp(q.packets[slot]+58,(uint8_t[]){192,0,2,2},4)==0);assert(csum(q.packets[slot]+14,20)==0&&csum(q.packets[slot]+34,308)==0);
    q.head=q.tail=q.count=0;memset(d+240,0,72);d[240]=53;d[241]=1;d[242]=3;d[243]=50;d[244]=4;d[245]=192;d[246]=0;d[247]=2;d[248]=2;d[249]=54;d[250]=4;memcpy(d+251,ip,4);d[255]=255;
    assert(e1000_loopback_peer_sink(&p,dh,sizeof dh)&&q.count==1&&p.dhcp_replies==2);slot=q.head;assert(q.packets[slot][42]==2&&q.packets[slot][42+240+2]==5);
    q.head=q.tail=q.count=0;d[247]=3;assert(e1000_loopback_peer_sink(&p,dh,sizeof dh)&&q.count==0&&p.dhcp_replies==2);
    puts("e1000 loopback ARP peer response tests passed");return 0;
}
