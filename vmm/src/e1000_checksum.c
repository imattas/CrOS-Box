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
