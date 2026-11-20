#include "e1000_checksum.h"
/* Intel 317453006EN 3.2.9/13.4.47 and RFC 1071 sections 1-3.
 * Explicit octet ordering avoids host endian/alignment dependence. */
bool e1000_packet_checksum(const uint8_t *packet,size_t length,unsigned pcss,uint16_t *out) {
    if(!packet || !out || pcss>255 || pcss>=length)return false;
    const uint8_t *p=packet+pcss;size_t remaining=length-pcss;
    uint32_t sum=0;
    while(remaining>=2) {
        sum+=((uint32_t)p[0]<<8)|p[1];
        sum=(sum&0xffff)+(sum>>16); /* bounded for arbitrary host buffer sizes */
        p+=2;remaining-=2;
    }
    if(remaining)sum+=(uint32_t)p[0]<<8;
    sum=(sum&0xffff)+(sum>>16);
    *out=(uint16_t)~sum;return true;
}
static unsigned be16(const uint8_t *p) {return ((unsigned)p[0]<<8)|p[1];}
bool e1000_ipv4_checksums(const uint8_t *ip,size_t length,bool transport,
                          struct e1000_checksum_flags *out) {
    if(!ip || !out || length<20 || (ip[0]>>4)!=4)return false;
    unsigned header=(ip[0]&15)*4,total=be16(ip+2),fragment=be16(ip+6);
    if(header<20 || total<header || total>length || (fragment&0x8000) ||
       ip[9]==4 || ip[9]==41)return false; /* tunnel processing not modeled */
    bool source_route=false;
    for(unsigned i=20;i<header;) {
        unsigned kind=ip[i];
        if(!kind)break;
        if(kind==1){i++;continue;}
        if(i+1>=header || ip[i+1]<2 || ip[i+1]>header-i)return false;
        source_route|=kind==131 || kind==137;i+=ip[i+1];
    }
    uint16_t checksum;
    if(!e1000_packet_checksum(ip,header,0,&checksum))return false;
    struct e1000_checksum_flags result={0x40,checksum?0x40:0};
    if(!transport || (fragment&0x3fff) || (ip[9]!=6 && ip[9]!=17)) {
        *out=result;return true;
    }
    if(checksum || source_route)return false;
    const uint8_t *segment=ip+header;unsigned bytes=total-header;
    if(ip[9]==17) {
        if(bytes<8 || be16(segment+4)!=bytes || !be16(segment+6))return false;
    } else if(bytes<20 || (segment[12]>>4)<5 || (unsigned)(segment[12]>>4)*4>bytes)
        return false;
    /* RFC 768 / RFC 9293: source/destination, zero, protocol, segment length. */
    uint8_t pseudo[12];
    for(unsigned i=0;i<8;i++)pseudo[i]=ip[12+i];
    pseudo[8]=0;pseudo[9]=ip[9];pseudo[10]=(uint8_t)(bytes>>8);pseudo[11]=(uint8_t)bytes;
    uint16_t pseudo_checksum,segment_checksum;
    if(!e1000_packet_checksum(pseudo,12,0,&pseudo_checksum) ||
       !e1000_packet_checksum(segment,bytes,0,&segment_checksum))return false;
    uint32_t sum=(uint16_t)~pseudo_checksum+(uint32_t)(uint16_t)~segment_checksum;
    sum=(sum&0xffff)+(sum>>16);
    result.status|=0x20;
    if(sum!=0xffff)result.errors|=0x20;
    *out=result;return true;
}
bool e1000_ipv6_checksums(const uint8_t *ip,size_t length,struct e1000_checksum_flags *out) {
    if(!ip || !out || length<40 || (ip[0]>>4)!=6)return false;
    unsigned payload=be16(ip+4),end=40+payload,offset=40,next=ip[6];
    if(!payload || end>length)return false; /* no jumbo-payload option model */
    while(next==0 || next==60) {
        if(end-offset<8 || (next==0 && offset!=40))return false;
        unsigned size=8u*(ip[offset+1]+1u);
        if(size>64 || size>end-offset || offset-40+size>64)return false;
        for(unsigned i=offset+2;i<offset+size;) {
            unsigned kind=ip[i];if(!kind){i++;continue;}
            if(kind!=1 || i+1>=offset+size || ip[i+1]>offset+size-i-2)return false;
            i+=2u+ip[i+1];
        }
        next=ip[offset];offset+=size;
    }
    if(next!=6 && next!=17)return false;
    unsigned bytes=end-offset;const uint8_t *segment=ip+offset;
    if(next==17) {
        if(bytes<8 || be16(segment+4)!=bytes || !be16(segment+6))return false;
    } else if(bytes<20 || (segment[12]>>4)<5 || (unsigned)(segment[12]>>4)*4>bytes)
        return false;
    /* RFC 8200 section 8.1: upper-layer length excludes extension headers. */
    uint8_t pseudo[40]={0};
    for(unsigned i=0;i<32;i++)pseudo[i]=ip[8+i];
    pseudo[34]=(uint8_t)(bytes>>8);pseudo[35]=(uint8_t)bytes;pseudo[39]=(uint8_t)next;
    uint16_t a,b;
    if(!e1000_packet_checksum(pseudo,40,0,&a) ||
       !e1000_packet_checksum(segment,bytes,0,&b))return false;
    uint32_t sum=(uint16_t)~a+(uint32_t)(uint16_t)~b;sum=(sum&0xffff)+(sum>>16);
    *out=(struct e1000_checksum_flags){0x20,sum==0xffff?0:0x20};return true;
}
bool e1000_frame_checksums(const uint8_t *frame,size_t length,
                            const struct e1000_checksum_control *c,struct e1000_checksum_flags *out) {
    if(!frame || !c || !out || length<14)return false;
    unsigned type=be16(frame+12);size_t offset=14,end=length;
    if(type==c->vlan_ethertype) {
        if(length<18)return false;
        type=be16(frame+16);offset=18;
    }
    if(type<=1500) {
        if(type<8 || type>length-offset)return false;
        end=offset+type;
        if(frame[offset]!=0xaa || frame[offset+1]!=0xaa || frame[offset+2]!=3 ||
           frame[offset+3] || frame[offset+4] || frame[offset+5])return false;
        type=be16(frame+offset+6);offset+=8;
    }
    if(type==0x0800 && c->ipv4)return e1000_ipv4_checksums(frame+offset,end-offset,c->transport,out);
    if(type==0x86dd && c->ipv6 && c->transport)return e1000_ipv6_checksums(frame+offset,end-offset,out);
    return false;
}
