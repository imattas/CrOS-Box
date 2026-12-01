#include "ec_read_commands.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static bool forbidden(void *c,uint32_t o,uint8_t *p,size_t n){(void)c;(void)o;(void)p;(void)n;abort();}
static unsigned u32(const uint8_t *p){return p[0]|(unsigned)p[1]<<8|(unsigned)p[2]<<16|(unsigned)p[3]<<24;}
int main(void){
 struct ec_read_backend b={forbidden,0,NULL};struct ec_packet_reply r,old;
 uint8_t p[4]={16,0,0,0};
 for(unsigned v=0;v<2;v++)assert(ec_read_commands(&b,8,(uint8_t)v,p,v?2:1,&r)&&r.size==4&&u32(r.data)==7);
 for(unsigned v=0;v<3;v++)for(unsigned banks=0;banks<=65535;banks++){
  p[0]=(uint8_t)banks;p[1]=(uint8_t)(banks>>8);p[2]=0xff;p[3]=0xa5;
  memset(&r,0x5a,sizeof r);assert(ec_read_commands(&b,16,(uint8_t)v,p,4,&r)&&!r.result);
  assert(u32(r.data)==0x80000);
  if(v<2){
   assert(r.size==(v?24:16)&&u32(r.data+4)==1&&u32(r.data+8)==4096&&u32(r.data+12)==4096);
   assert(!u32(r.data+20));assert(u32(r.data+16)==(v?240:0x5a5a5a5a));
  }else{
   assert(!u32(r.data+4)&&u32(r.data+8)==240&&r.data[12]==1&&!r.data[13]);
   assert(r.data[14]==(banks?1:0)&&!r.data[15]&&r.size==(banks?24:16));
   const uint8_t descriptor[]={128,0,12,0,12,12,0,0};
   if(banks)assert(!memcmp(r.data+16,descriptor,8));
   else for(unsigned i=16;i<24;i++)assert(r.data[i]==0x5a);
  }
  for(unsigned i=24;i<248;i++)assert(r.data[i]==0x5a);
 }
 for(unsigned v=3;v<256;v++)assert(ec_read_commands(&b,16,(uint8_t)v,NULL,0,&r)&&r.result==6&&!r.size);
 memset(&r,0x5a,sizeof r);old=r;
 for(unsigned n=0;n<2;n++)assert(!ec_read_commands(&b,16,2,p,n,&r)&&!memcmp(&r,&old,sizeof r));
 assert(!ec_read_commands(&b,16,2,NULL,4,&r)&&!memcmp(&r,&old,sizeof r));
 /* Geometry does not implement erase/program or reboot. */
 for(unsigned cmd=18;cmd<=19;cmd++)assert(!ec_read_commands(&b,(uint16_t)cmd,0,p,4,&r)&&!memcmp(&r,&old,sizeof r));
 puts("EC flash geometry, descriptor bounds, retained bytes and unsupported mutation tests passed");return 0;
}
