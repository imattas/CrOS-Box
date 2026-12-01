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
static void put32(uint8_t *p,uint32_t v) { p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v; }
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
static bool respond_dhcp(struct e1000_loopback_peer *p,const uint8_t *f,size_t n) {
    if(n<14+20+8+240 || get16(f+12)!=0x0800 || (f[14]>>4)!=4 || f[23]!=17) return false;
    unsigned ihl=(f[14]&15)*4, u=14+ihl;
    if(ihl<20 || n<u+8+240 || get16(f+u)!=68 || get16(f+u+2)!=67) return false;
    const uint8_t *d=f+u+8; if(memcmp(d+236,(uint8_t[]){0x63,0x82,0x53,0x63},4) || d[0]!=1 || d[1]!=1 || d[2]!=6) return false;
    uint8_t type=0; const uint8_t *requested=NULL; const uint8_t *server=NULL;
    size_t off=240;
    while(off<312 && d[off]!=255) { if(d[off]==0){off++;continue;} if(off+1>=312||off+2+d[off+1]>312)return false; unsigned len=d[off+1];
        if(d[off]==53&&len==1) type=d[off+2]; else if(d[off]==50&&len==4) requested=d+off+2; else if(d[off]==54&&len==4) server=d+off+2; off+=2+len; }
    if(type!=1&&type!=3) return false; uint8_t yi[4]={192,0,2,2};
    if(type==3 && requested && memcmp(requested,yi,4)!=0) return false;
    if(type==3 && server && memcmp(server,p->ip,4)!=0) return false;
    uint8_t r[342]={0}; memset(r,0xff,6); memcpy(r+6,p->mac,6); put16(r+12,0x0800);
    uint8_t *ip=r+14,*udp=r+34,*out=udp+8; ip[0]=0x45;put16(ip+2,328);ip[8]=64;ip[9]=17;memcpy(ip+16,yi,4);memcpy(ip+20,p->ip,4);
    put16(udp,67);put16(udp+2,68);put16(udp+4,308); memcpy(out,d,240);out[0]=2;memcpy(out+16,yi,4);memcpy(out+20,p->ip,4);memcpy(out+28,d+28,16);
    size_t o=240;out[o++]=53;out[o++]=1;out[o++]=(uint8_t)(type==1?2:5);out[o++]=54;out[o++]=4;memcpy(out+o,p->ip,4);o+=4;
    out[o++]=51;out[o++]=4;put32(out+o,3600);o+=4;out[o++]=1;out[o++]=4;memcpy(out+o,(uint8_t[]){255,255,255,0},4);o+=4;
    out[o++]=3;out[o++]=4;memcpy(out+o,p->ip,4);o+=4;out[o++]=6;out[o++]=4;memcpy(out+o,p->ip,4);o+=4;out[o++]=255;
    put16(udp+6,checksum(udp,308));put16(ip+10,checksum(ip,20));
    if(!e1000_loopback_sink(p->queue,r,sizeof r))return false;p->dhcp_replies++;return true;
}
bool e1000_loopback_peer_init(struct e1000_loopback_peer *p,struct e1000_loopback *q,
                              const uint8_t mac[6],const uint8_t ip[4]) {
    if(!p||!q||!mac||!ip)return false; *p=(struct e1000_loopback_peer){.queue=q};
    memcpy(p->mac,mac,6);memcpy(p->ip,ip,4);return true;
}
bool e1000_loopback_peer_sink(void *ctx,const uint8_t *f,size_t n) {
    struct e1000_loopback_peer *p=ctx; if(!p||!f||!n)return false;
    if(respond_arp(p,f,n)||respond_icmp(p,f,n)||respond_dhcp(p,f,n))return true;
    return true;
}
