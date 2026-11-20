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
