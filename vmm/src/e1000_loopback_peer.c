#include "e1000_loopback_peer.h"
#include <string.h>

static uint16_t get16(const uint8_t *p) { return (uint16_t)p[0] << 8 | p[1]; }
static void put16(uint8_t *p,uint16_t v) { p[0]=(uint8_t)(v>>8); p[1]=(uint8_t)v; }
static uint32_t sum16(const uint8_t *p,size_t n) {
    uint32_t s=0; while(n>=2){s+=get16(p);p+=2;n-=2;} if(n)s+=(uint32_t)p[0]<<8; return s;
}
static uint16_t checksum(const uint8_t *p,size_t n) {
    uint32_t s=sum16(p,n); while(s>>16)s=(s&0xffff)+(s>>16); return (uint16_t)~s;
}
static bool target(const struct e1000_loopback_peer *p,const uint8_t *ip) {
    return !memcmp(p->ip,ip,4);
}
static bool respond_arp(struct e1000_loopback_peer *p,const uint8_t *f,size_t n) {
    if(n<42 || get16(f+12)!=0x0806 || get16(f+14)!=1 || get16(f+16)!=0x0800 ||
       f[18]!=6 || f[19]!=4 || get16(f+20)!=1 || !target(p,f+38))return false;
    /* RX descriptors include the four-byte Ethernet FCS; the pinned e1000
     * driver removes it before handing the frame to the network stack. */
    uint8_t r[64]; memset(r,0,sizeof r); memcpy(r,f+22,6); memcpy(r+6,p->mac,6);
    put16(r+12,0x0806); put16(r+14,1); put16(r+16,0x0800); r[18]=6;r[19]=4;put16(r+20,2);
    memcpy(r+22,p->mac,6); memcpy(r+28,p->ip,4); memcpy(r+32,f+22,6); memcpy(r+38,f+28,4);
    if(!e1000_loopback_sink(p->queue,r,sizeof r))return false; p->replies++; return true;
}
static bool respond_icmp(struct e1000_loopback_peer *p,const uint8_t *f,size_t n) {
    if(n<42 || get16(f+12)!=0x0800 || (f[14]>>4)!=4 || f[23]!=1 || !target(p,f+30))return false;
    unsigned ihl=(f[14]&15)*4; if(ihl<20 || n<14+ihl+8 || f[14+ihl]!=8)return false;
    size_t frame_len=n<60?60:n;
    uint8_t r[65535+4]; if(frame_len>65535)return false; memset(r,0,frame_len+4); memcpy(r,f,n);
    memcpy(r,f+6,6); memcpy(r+6,p->mac,6); memcpy(r+26,p->ip,4); memcpy(r+30,f+26,4);
    r[14+ihl]=0; r[14+ihl+2]=0; r[14+ihl+3]=0;
    put16(r+14+ihl+2,checksum(r+14+ihl,n-14-ihl));
    r[24]=r[25]=0; put16(r+24,checksum(r+14,ihl));
    if(!e1000_loopback_sink(p->queue,r,frame_len+4))return false; p->replies++; return true;
}
bool e1000_loopback_peer_init(struct e1000_loopback_peer *p,struct e1000_loopback *q,
                              const uint8_t mac[6],const uint8_t ip[4]) {
    if(!p||!q||!mac||!ip)return false; *p=(struct e1000_loopback_peer){.queue=q};
    memcpy(p->mac,mac,6);memcpy(p->ip,ip,4);return true;
}
bool e1000_loopback_peer_sink(void *ctx,const uint8_t *f,size_t n) {
    struct e1000_loopback_peer *p=ctx; if(!p||!f||!n)return false;
    if(respond_arp(p,f,n)||respond_icmp(p,f,n))return true;
    return true;
}
