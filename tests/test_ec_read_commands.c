#include "ec_read_commands.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t flash[EVE_EC_FLASH_SIZE];
static unsigned reads;
static bool fail_read;
static bool read_flash(void *ctx,uint32_t off,uint8_t *out,size_t n){
    assert(ctx==flash&&off<=sizeof flash&&n<=sizeof flash-off);reads++;
    memcpy(out,flash+off,n);return !fail_read;
}
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t get32(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
int main(int argc,char **argv){
    assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);assert(fread(flash,1,sizeof flash,f)==sizeof flash);assert(fgetc(f)==EOF);assert(!fclose(f));
    struct ec_read_backend b={read_flash,flash,NULL};struct ec_packet_reply r;
    uint8_t p[256]={0};
    put32(p,1);p[4]=0xd1;p[5]=0x18;p[6]=1;p[7]=0;
    assert(ec_read_commands(&b,0x117,0,p,8,&r)&&!r.result&&!r.size);
    put32(p,0);assert(ec_read_commands(&b,0x117,0,p,8,&r)&&r.result==2&&!r.size);
    put32(p,2);assert(ec_read_commands(&b,0x117,0,p,8,&r)&&r.result==3&&!r.size);
    assert(!ec_read_commands(&b,0x117,1,p,8,&r));
    for(unsigned i=0;i<1000;i++){uint32_t v=0xffffffffu-i*1234567u;put32(p,v);
        assert(ec_read_commands(&b,1,0,p,4,&r)&&r.result==0&&r.size==4&&get32(r.data)==v+0x01020304u);}
    assert(!reads);
    for(unsigned v=0;v<256;v++) {
        assert(ec_read_commands(&b,0x102,(uint8_t)v,NULL,0,&r));
        if(v==0)assert(!r.result&&r.size==1&&r.data[0]==2);
        else assert(r.result==6&&!r.size);
    }

    assert(ec_read_commands(&b,13,0,NULL,0,&r)&&!r.result&&r.size==8&&get32(r.data)==0x8347feea&&!get32(r.data+4));
    assert(ec_read_commands(&b,13,255,NULL,0,&r)&&r.result==6&&!r.size);
    assert(ec_read_commands(&b,11,0,NULL,0,&r)&&r.result==0&&r.size==12);
    const uint8_t info[]={8,0,0,0,0,1,0,1,0,0,0,0};assert(!memcmp(r.data,info,12));
    for(uint32_t off=0;off<sizeof flash;){size_t n=sizeof flash-off;if(n>248)n=248;put32(p,off);put32(p+4,(uint32_t)n);
        assert(ec_read_commands(&b,17,0,p,8,&r)&&r.result==0&&r.size==n&&!memcmp(r.data,flash+off,n));off+=(uint32_t)n;}
    put32(p,388);put32(p+4,32);assert(ec_read_commands(&b,17,0,p,8,&r)&&!memcmp(r.data,"eve_v1.1.6585-859d2ea99",21));
    flash[388]^=1;assert(ec_read_commands(&b,17,0,p,8,&r)&&r.data[0]==flash[388]);flash[388]^=1;
    unsigned before=reads;put32(p,EVE_EC_FLASH_SIZE);put32(p+4,1);
    assert(ec_read_commands(&b,17,0,p,8,&r)&&r.result==2&&r.size==0&&reads==before);
    put32(p,0xffffffffu);assert(ec_read_commands(&b,17,0,p,8,&r)&&r.result==2&&reads==before);
    put32(p+4,249);assert(ec_read_commands(&b,17,0,p,8,&r)&&r.result==11&&reads==before);
    put32(p,EVE_EC_FLASH_SIZE);put32(p+4,0);assert(ec_read_commands(&b,17,0,p,8,&r)&&r.result==0&&r.size==0);
    put32(p,0);put32(p+4,8);fail_read=true;
    assert(ec_read_commands(&b,17,0,p,8,&r)&&r.result==2&&r.size==0);fail_read=false;
    assert(ec_read_commands(&b,17,1,p,8,&r)&&r.result==6&&r.size==0);
    memset(&r,0x5a,sizeof r);struct ec_packet_reply saved=r;before=reads;
    for(unsigned cmd=0;cmd<256;cmd++)if(cmd!=1&&cmd!=8&&cmd!=11&&cmd!=13&&cmd!=16&&cmd!=17&&cmd!=0x117&&cmd!=0xa9){assert(!ec_read_commands(&b,(uint16_t)cmd,0,p,8,&r));assert(!memcmp(&r,&saved,sizeof r));}
    assert(reads==before);
    for(unsigned v=0;v<256;v++)assert(ec_read_commands(&b,0x400b,(uint8_t)v,NULL,0,&r)&&r.result==1&&!r.size);
    for(unsigned v=0;v<256;v++)assert(ec_read_commands(&b,0x105,(uint8_t)v,NULL,0,&r)&&r.result==1&&!r.size);
    for(unsigned v=0;v<256;v++)assert(ec_read_commands(&b,0x134,(uint8_t)v,NULL,0,&r)&&r.result==1&&!r.size);
    for(unsigned v=0;v<256;v++)assert(ec_read_commands(&b,0xa9,(uint8_t)v,NULL,0,&r)&&r.result==1&&!r.size);
    p[0]=0x67;p[1]=0;
    assert(ec_read_commands(&b,8,0,p,1,&r)&&!r.result&&r.size==4&&get32(r.data)==1);
    assert(ec_read_commands(&b,8,1,p,2,&r)&&!r.result&&r.size==4&&get32(r.data)==1);
    p[1]=1;assert(ec_read_commands(&b,8,0,p,2,&r)&&!r.result&&get32(r.data)==1);
    memset(&r,0x5a,sizeof r);
    assert(!ec_read_commands(&b,8,1,p,2,&r)&&!memcmp(&r,&saved,sizeof r));
    assert(!ec_read_commands(&b,8,0,NULL,0,&r)&&!memcmp(&r,&saved,sizeof r));
    assert(!ec_read_commands(&b,8,1,p,1,&r)&&!memcmp(&r,&saved,sizeof r));
    assert(ec_read_commands(&b,8,2,NULL,0,&r)&&r.result==6&&!r.size);
    memset(&r,0x5a,sizeof r);
    assert(reads==before);
    assert(!ec_read_commands(&b,0x4011,0,p,8,&r)&&!memcmp(&r,&saved,sizeof r));
    assert(!ec_read_commands(&b,1,0,p,3,&r)&&!memcmp(&r,&saved,sizeof r));
    assert(!ec_read_commands(&b,17,0,p,7,&r)&&!memcmp(&r,&saved,sizeof r));
    assert(!ec_read_commands(NULL,11,0,NULL,0,&r));
    assert(!ec_read_commands(&b,17,0,NULL,8,&r));
    assert(!ec_read_commands(&b,11,0,NULL,0,NULL));
    struct ec_read_backend missing={0};assert(!ec_read_commands(&missing,11,0,NULL,0,&r));
    /* Complete host packet -> real backing bytes -> checksummed response. */
    memset(p,0,sizeof p);p[0]=3;p[2]=17;p[6]=8;put32(p+8,388);put32(p+12,32);
    uint8_t sum=0;for(unsigned i=0;i<16;i++)sum+=p[i];p[1]=(uint8_t)-sum;
    uint8_t out[256];size_t written=0;assert(ec_host_packet(p,256,out,256,&written,ec_read_commands,&b));
    assert(written==40&&out[2]==0&&!memcmp(out+8,flash+388,32));sum=0;for(size_t i=0;i<written;i++)sum+=out[i];assert(!sum);
    puts("Original EC backing read, HELLO and protocol-info component tests passed");return 0;
}
