#include "e1000_checksum.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned decode(uint8_t *p,const char *hex) {
    unsigned n=0,v;while(*hex){assert(sscanf(hex,"%2x",&v)==1);p[n++]=(uint8_t)v;hex+=2;}return n;
}
static void reject(uint8_t *p,size_t n) {
    struct e1000_checksum_flags out={0xa5,0x5a};uint8_t saved[256];memcpy(saved,p,256);
    assert(!e1000_ipv6_checksums(p,n,&out));
    assert(out.status==0xa5 && out.errors==0x5a && !memcmp(saved,p,256));
}
int main(void) {
    const char *vectors[]={
        "60000000000b114020010db800000000000000000000000120010db800000000000000000000000230390035000b6ff3010203",
        "600000000017064020010db800000000000000000000000120010db8000000000000000000000002303901bb0000000100000000501810000e5e0000010203"};
    uint8_t p[256]={0},original[256]={0};struct e1000_checksum_flags out;
    for(unsigned v=0;v<2;v++) {
        unsigned n=decode(original,vectors[v]);memcpy(p,original,256);
        assert(e1000_ipv6_checksums(p,n,&out) && out.status==0x20 && !out.errors);
        p[n]=0xff;assert(e1000_ipv6_checksums(p,n+1,&out) && !out.errors);
        p[n-1]^=1;assert(e1000_ipv6_checksums(p,n,&out) && out.errors==0x20);
        p[n-1]^=1;p[23]^=1;assert(e1000_ipv6_checksums(p,n,&out) && out.errors==0x20);
        memcpy(p,original,256);for(unsigned end=0;end<n;end++)reject(p,end);
        for(unsigned kind=0;kind<2;kind++)for(unsigned extra=8;extra<=64;extra+=8) {
            memcpy(p,original,40);memset(p+40,0,extra);
            memcpy(p+40+extra,original+40,n-40);
            p[5]=(uint8_t)(original[5]+extra);p[6]=kind?60:0;
            p[40]=original[6];p[41]=(uint8_t)(extra/8-1);
            assert(e1000_ipv6_checksums(p,n+extra,&out) && out.status==0x20 && !out.errors);
        }
        /* Two extension headers; padding options need not affect pseudo length. */
        memcpy(p,original,40);memset(p+40,0,16);memcpy(p+56,original+40,n-40);
        p[5]=(uint8_t)(original[5]+16);p[6]=0;p[40]=60;p[48]=original[6];
        p[42]=1;p[43]=4;
        assert(e1000_ipv6_checksums(p,n+16,&out) && !out.errors);
        p[43]=7;reject(p,n+16);p[43]=4;p[42]=0xc9;reject(p,n+16);
        /* Neither processed nor wire-state routing headers are admitted. */
        memcpy(p,original,40);memset(p+40,0,24);memcpy(p+64,original+40,n-40);
        p[5]=(uint8_t)(original[5]+24);p[6]=43;p[40]=original[6];p[41]=2;p[42]=2;
        reject(p,n+24);
        p[43]=1;reject(p,n+24);p[43]=0;p[42]=99;reject(p,n+24);
        memcpy(p,original,40);memset(p+40,0,72);memcpy(p+112,original+40,n-40);
        p[5]=(uint8_t)(original[5]+72);p[6]=0;p[40]=original[6];p[41]=8;reject(p,n+72);
        memcpy(p,original,256);p[6]=44;reject(p,n);p[6]=41;reject(p,n);
        p[6]=59;reject(p,n);p[6]=original[6];p[5]=0;reject(p,n);
        memcpy(p,original,256);p[0]=0x40;reject(p,n);
    }
    unsigned n=decode(p,vectors[0]);p[46]=p[47]=0;reject(p,n);
    n=decode(p,vectors[0]);p[45]=10;reject(p,n);
    n=decode(p,vectors[1]);p[52]=0x40;reject(p,n);p[52]=0xf0;reject(p,n);
    assert(!e1000_ipv6_checksums(NULL,40,&out));assert(!e1000_ipv6_checksums(p,n,NULL));
    puts("E1000 IPv6 checksum vectors, bounded extensions, corruption and explicit-stop tests passed");
}
