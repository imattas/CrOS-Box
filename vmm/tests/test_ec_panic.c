#include "ec_panic.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void put32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));}
int main(void){
 struct ec_panic p;ec_panic_init(&p);struct ec_packet_reply r;memset(&r,0x5a,sizeof r);
 assert(ec_panic_command(&p,0xd3,0,NULL,0,&r)&&!r.result&&!r.size);
 for(unsigned i=0;i<116;i++)assert(!p.record[i]);
 for(unsigned size=0;size<=116;size++)for(unsigned flags=0;flags<256;flags+=17){
  for(unsigned i=0;i<116;i++)p.record[i]=(uint8_t)(i*13);
  p.record[2]=(uint8_t)flags;put32(p.record+108,size);put32(p.record+112,0x21636e50);
  uint8_t before[116];memcpy(before,p.record,116);memset(r.data,0x5a,sizeof r.data);
  assert(ec_panic_command(&p,0xd3,0,NULL,0,&r)&&!r.result&&r.size==size);
  assert(!memcmp(r.data,before,size)&&p.record[2]==(flags|4));
  for(unsigned i=size;i<248;i++)assert(r.data[i]==0x5a);
  before[2]|=4;assert(!memcmp(before,p.record,116));
  assert(ec_panic_command(&p,0xd3,0,NULL,0,&r)&&!memcmp(r.data,before,size));
 }
 put32(p.record+108,117);struct ec_panic saved=p;struct ec_packet_reply old=r;
 assert(!ec_panic_command(&p,0xd3,0,NULL,0,&r));assert(!memcmp(&p,&saved,sizeof p)&&!memcmp(&r,&old,sizeof r));
 put32(p.record+108,0xffffffff);saved=p;
 assert(!ec_panic_command(&p,0xd3,0,NULL,0,&r)&&!memcmp(&p,&saved,sizeof p));
 for(unsigned v=1;v<256;v++)assert(ec_panic_command(&p,0xd3,(uint8_t)v,NULL,0,&r)&&r.result==6&&!r.size&&!memcmp(&p,&saved,sizeof p));
 old=r;assert(!ec_panic_command(&p,0xd2,0,NULL,0,&r));
 assert(!ec_panic_command(&p,0xd3,0,NULL,1,&r));assert(!ec_panic_command(NULL,0xd3,0,NULL,0,&r));
 assert(!ec_panic_command(&p,0xd3,0,NULL,0,NULL));assert(!memcmp(&r,&old,sizeof r));
 put32(p.record+112,0);saved=p;assert(ec_panic_command(&p,0xd3,0,NULL,0,&r)&&!r.result&&!r.size&&!memcmp(&p,&saved,sizeof p));
 ec_panic_init(&p);for(unsigned i=0;i<116;i++)assert(!p.record[i]);
 puts("Panic retained bytes, copy-before-consumption, repeated reads, sizes and rejection passed");return 0;
}
