#include "e1000_checksum.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned decode(uint8_t *p,const char *hex) {
    unsigned n=0,v;while(*hex){assert(sscanf(hex,"%2x",&v)==1);p[n++]=(uint8_t)v;hex+=2;}return n;
}
static void fix_ip(uint8_t *p) {
    uint16_t checksum;p[10]=p[11]=0;
    assert(e1000_packet_checksum(p,(p[0]&15)*4,0,&checksum));
    p[10]=(uint8_t)(checksum>>8);p[11]=(uint8_t)checksum;
}
static void reject(uint8_t *p,size_t n,bool transport) {
    struct e1000_checksum_flags out={0xa5,0x5a};uint8_t before[128];memcpy(before,p,128);
    assert(!e1000_ipv4_checksums(p,n,transport,&out));
    assert(out.status==0xa5 && out.errors==0x5a && !memcmp(before,p,128));
}
int main(void) {
    /* Fixed synthetic vectors independently generated with Python network-word
     * arithmetic. UDP/TCP, odd payloads, IPv4/TCP options, nonzero checksums. */
    const char *vectors[]={
        "4500001f1234400040113c63c0000201c633640230390035000bdf30010203",
        "46000023123440004011395dc0000201c63364020101010130390035000bdf30010203",
        "4500002b1234400040063c62c0000201c6336402303901bb0000000100000000501810007d9b0000010203",
        "460000331234400040063958c0000201c633640201010101303901bb0000000100000000601810006b95000001010101010203"};
    uint8_t p[128]={0};struct e1000_checksum_flags out;
    for(unsigned i=0;i<4;i++) {
        unsigned n=decode(p,vectors[i]);
        assert(e1000_ipv4_checksums(p,n,true,&out) && out.status==0x60 && out.errors==0);
        assert(e1000_ipv4_checksums(p,n,false,&out) && out.status==0x40 && out.errors==0);
        p[n]=0xff;assert(e1000_ipv4_checksums(p,n+1,true,&out) && !out.errors);
        p[n-1]^=1;
        assert(e1000_ipv4_checksums(p,n,true,&out) && out.status==0x60 && out.errors==0x20);
        p[n-1]^=1;p[8]^=1;
        assert(e1000_ipv4_checksums(p,n,false,&out) && out.status==0x40 && out.errors==0x40);
        reject(p,n,true);p[8]^=1;
        for(unsigned end=0;end<n;end++)reject(p,end,true);
        /* First and subsequent fragments: only IP checksum offload. */
        p[6]=0x20;p[7]=0;fix_ip(p);
        assert(e1000_ipv4_checksums(p,n,true,&out) && out.status==0x40 && !out.errors);
        p[6]=0;p[7]=1;fix_ip(p);
        assert(e1000_ipv4_checksums(p,n,true,&out) && out.status==0x40 && !out.errors);
    }
    unsigned n=decode(p,vectors[0]);p[26]=p[27]=0;reject(p,n,true);
    assert(e1000_ipv4_checksums(p,n,false,&out) && !out.errors);
    n=decode(p,vectors[0]);p[25]=10;reject(p,n,true);
    n=decode(p,vectors[2]);p[32]=0x40;reject(p,n,true);
    p[32]=0xf0;reject(p,n,true);
    n=decode(p,vectors[0]);p[9]=1;fix_ip(p);
    assert(e1000_ipv4_checksums(p,n,true,&out) && out.status==0x40 && !out.errors);
    p[9]=4;fix_ip(p);reject(p,n,true);p[9]=41;fix_ip(p);reject(p,n,false);
    n=decode(p,vectors[1]);p[20]=131;p[21]=4;fix_ip(p);reject(p,n,true);
    assert(e1000_ipv4_checksums(p,n,false,&out) && out.status==0x40);
    p[20]=7;p[21]=5;fix_ip(p);reject(p,n,true);
    n=decode(p,vectors[0]);p[0]=0x65;reject(p,n,true);
    p[0]=0x44;reject(p,n,true);p[0]=0x45;p[3]=19;reject(p,n,true);
    n=decode(p,vectors[0]);p[6]|=0x80;fix_ip(p);reject(p,n,true);
    assert(!e1000_ipv4_checksums(NULL,20,true,&out));
    assert(!e1000_ipv4_checksums(p,n,true,NULL));
    puts("E1000 IPv4/TCP/UDP checksums: fixed vectors, errors, options, fragments and explicit stops passed");
}
