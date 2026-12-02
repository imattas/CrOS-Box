#include "ec_host_packet.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static unsigned calls;
static bool supported=true;
static size_t reply_size=4;
static uint16_t reply_result;
static bool partial(void *ctx,uint16_t cmd,uint8_t ver,const uint8_t *data,size_t n,struct ec_packet_reply *r){
    (void)ctx;assert(cmd==0x1234&&ver==7&&n==4&&data[0]==0xa5);
    r->size=28;r->data[0]=0x41;r->data[27]=0x32;
    return supported;
}
static uint8_t checksum(const uint8_t *p,size_t n){uint8_t s=0;while(n--)s+=*p++;return s;}
static bool command(void *ctx,uint16_t cmd,uint8_t version,const uint8_t *data,size_t n,struct ec_packet_reply *r){
    assert(ctx==&calls);calls++;
    if(!supported)return false;
    assert(cmd==0x1234&&version==7&&n<=248);
    r->result=reply_result;r->size=reply_size;
    for(size_t i=0;i<reply_size&&i<sizeof r->data;i++)r->data[i]=n?data[i%n]:0;
    return true;
}
static void request(uint8_t *p,size_t n){
    memset(p,0xa5,256);p[0]=3;p[1]=0;p[2]=0x34;p[3]=0x12;p[4]=7;p[5]=0;p[6]=(uint8_t)n;p[7]=(uint8_t)(n>>8);
    if(n<=248)p[1]=(uint8_t)-checksum(p,8+n);
}
static void result(uint8_t *out,size_t n,unsigned code,size_t payload){
    assert(n==8+payload&&out[0]==3&&out[2]==code&&out[3]==0);
    assert(out[4]==payload&&out[5]==0&&out[6]==0&&out[7]==0&&!checksum(out,n));
}
int main(void){
    uint8_t in[256],out[258];size_t n=99;request(in,4);memset(out,0xcc,sizeof out);
    assert(ec_host_packet(in,256,out+1,256,&n,command,&calls));result(out+1,n,0,4);
    assert(calls==1&&out[0]==0xcc&&out[257]==0xcc&&!memcmp(out+9,in+8,4));
    /* Padding beyond declared data does not participate in the checksum. */
    in[255]^=1;assert(ec_host_packet(in,256,out,256,&n,command,&calls));
    unsigned prior=calls;in[8]^=1;assert(ec_host_packet(in,256,out,256,&n,command,&calls));result(out,n,7,0);assert(calls==prior);
    request(in,4);in[0]=2;assert(ec_host_packet(in,256,out,256,&n,command,&calls));result(out,n,12,0);
    request(in,249);assert(ec_host_packet(in,256,out,256,&n,command,&calls));result(out,n,13,0);
    for(size_t z=0;z<8;z++){assert(ec_host_packet(in,z,out,256,&n,command,&calls));result(out,n,13,0);}
    assert(ec_host_packet(in,257,out,256,&n,command,&calls));result(out,n,13,0);
    request(in,4);assert(ec_host_packet(in,11,out,256,&n,command,&calls));result(out,n,13,0);
    request(in,248);reply_size=248;assert(ec_host_packet(in,256,out,256,&n,command,&calls));result(out,n,0,248);
    reply_size=249;assert(ec_host_packet(in,256,out,256,&n,command,&calls));result(out,n,14,0);
    reply_size=4;reply_result=3;assert(ec_host_packet(in,256,out,256,&n,command,&calls));result(out,n,3,0);reply_result=0;
    assert(ec_host_packet(in,256,out,8,&n,command,&calls));result(out,n,14,0);
    /* RO firmware does not reject reserved request byte; it remains checksummed. */
    request(in,4);in[5]=1;in[1]--;assert(ec_host_packet(in,12,out,256,&n,command,&calls));result(out,n,0,4);
    request(in,4);assert(ec_host_packet(in,256,in,256,&n,command,&calls));result(in,n,0,4);
    request(in,0);reply_size=0;assert(ec_host_packet(in,8,out,256,&n,command,&calls));result(out,n,0,0);
    supported=false;memset(out,0xcc,sizeof out);n=99;
    assert(!ec_host_packet(in,256,out,256,&n,command,&calls));assert(n==99);
    for(size_t i=0;i<sizeof out;i++)assert(out[i]==0xcc);
    assert(!ec_host_packet(in,256,out,7,&n,command,&calls));
    assert(!ec_host_packet(in,256,out,257,&n,command,&calls));
    assert(!ec_host_packet(NULL,256,out,256,&n,command,&calls));
    assert(!ec_host_packet(in,256,NULL,256,&n,command,&calls));
    assert(!ec_host_packet(in,256,out,256,NULL,command,&calls));
    assert(!ec_host_packet(in,256,out,256,&n,NULL,&calls));
    supported=true;request(in,4);memset(out,0xcc,sizeof out);
    assert(ec_host_packet_preserve(in,256,out+1,256,&n,partial,NULL));result(out+1,n,0,28);
    assert(out[0]==0xcc&&out[257]==0xcc&&out[9]==0x41&&out[36]==0x32);
    for(unsigned i=10;i<36;i++)assert(out[i]==0xcc);
    request(in,4);assert(ec_host_packet_preserve(in,256,in,256,&n,partial,NULL));result(in,n,0,28);
    assert(in[8]==0x41&&in[35]==0x32);for(unsigned i=9;i<35;i++)assert(in[i]==0xa5);
    request(in,4);memset(out,0xcc,sizeof out);supported=false;n=99;
    assert(!ec_host_packet_preserve(in,256,out,256,&n,partial,NULL)&&n==99);
    for(unsigned i=0;i<sizeof out;i++)assert(out[i]==0xcc);
    supported=true;assert(ec_host_packet_preserve(in,256,out,8,&n,partial,NULL));result(out,n,14,0);
    for(unsigned i=8;i<sizeof out;i++)assert(out[i]==0xcc);
    assert(!ec_host_packet_preserve(in,256,out,7,&n,partial,NULL));
    assert(!ec_host_packet_preserve(in,256,out,257,&n,partial,NULL));
    puts("EC protocol-3 packet framing and retained shared payload passed");return 0;
}
