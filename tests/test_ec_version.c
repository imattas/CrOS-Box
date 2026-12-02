#include "ec_version.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t flash[0x80000];
static struct ec_version v, saved;
static void put32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(i*8));}
static void fixture(void){
 memset(flash,0,sizeof flash);put32(flash,0x2a3b4d5e);flash[4]=0xe1;flash[5]=0x54;
 flash[6]=4;flash[7]=3;put32(flash+9,0x10088000);put32(flash+13,0x10088171);
 put32(flash+25,0x200);flash[29]=0xf;put32(flash+0x44,0x10088171);
 put32(flash+0x180,0xce778899);put32(flash+0x1ac,0xceaabbdd);
 memcpy(flash+0x184,"RO",3);memcpy(flash+0x40140,flash+0x180,48);memcpy(flash+0x40144,"RW",3);
}
int main(void){
 fixture();memset(&v,0xa5,sizeof v);
 assert(ec_version_load_ro(&v,flash,sizeof flash));
 assert(v.image==1&&v.loaded==0x200&&v.entry==0x10088171);
 assert(!memcmp(v.program,flash+0x40,0x200)&&v.program[0x200]==0xa5);
 struct ec_packet_reply r,old;memset(&r,0x5a,sizeof r);
 assert(ec_version_command(&v,2,0,NULL,0,&r)&&!r.result&&r.size==100);
 assert(!strcmp((char *)r.data,"RO")&&!strcmp((char *)r.data+32,"RW"));
 for(unsigned i=3;i<32;i++)assert(r.data[i]==0x5a);
 for(unsigned i=35;i<96;i++)assert(r.data[i]==0x5a);
 assert(r.data[96]==1&&!r.data[97]&&!r.data[98]&&!r.data[99]);
 for(unsigned i=100;i<248;i++)assert(r.data[i]==0x5a);
 flash[0x184]='X';assert(ec_version_command(&v,2,0,NULL,0,&r)&&r.data[0]=='R');
 flash[0x40140]^=1;assert(ec_version_command(&v,2,0,NULL,0,&r)&&!r.data[32]);flash[0x40140]^=1;
 flash[0x4016c]^=1;assert(ec_version_command(&v,2,0,NULL,0,&r)&&!r.data[32]);flash[0x4016c]^=1;
 memset(flash+0x40144,'Z',32);assert(ec_version_command(&v,2,0,NULL,0,&r));
 for(unsigned i=32;i<63;i++)assert(r.data[i]=='Z');assert(!r.data[63]);
 for(unsigned version=1;version<256;version++)assert(ec_version_command(&v,2,(uint8_t)version,NULL,0,&r)&&r.result==6&&!r.size);
 old=r;saved=v;
 assert(!ec_version_command(&v,0xd2,0,NULL,0,&r)); /* Reboot remains unsupported. */
 assert(!ec_version_command(&v,2,0,NULL,1,&r));
 assert(!memcmp(&old,&r,sizeof r)&&!memcmp(&saved,&v,sizeof v));
 v.image=0;assert(!ec_version_command(&v,2,0,NULL,0,&r));v=saved;
 v.loaded=0x16f;assert(!ec_version_command(&v,2,0,NULL,0,&r));v=saved;
 /* Every rejected header preserves both the context and its backing memory. */
 const unsigned offsets[]={0,4,6,7,8,9,13,25,29,0x44};
 for(unsigned i=0;i<sizeof offsets/sizeof offsets[0];i++){
  fixture();flash[offsets[i]]^=1;
  assert(!ec_version_load_ro(&v,flash,sizeof flash)&&!memcmp(&saved,&v,sizeof v));
 }
 fixture();const uint32_t lengths[]={0,0x160,0x201,0x38010,0xffffffff};
 for(unsigned i=0;i<sizeof lengths/sizeof lengths[0];i++){
  put32(flash+25,lengths[i]);assert(!ec_version_load_ro(&v,flash,sizeof flash)&&!memcmp(&saved,&v,sizeof v));
 }
 fixture();put32(flash+13,0x10088201);put32(flash+0x44,0x10088201);
 assert(!ec_version_load_ro(&v,flash,sizeof flash)&&!memcmp(&saved,&v,sizeof v));
 fixture();assert(!ec_version_load_ro(&v,flash,sizeof flash-1));
 assert(!ec_version_load_ro(&v,(const uint8_t *)&v,sizeof flash));
 assert(!ec_version_load_ro(&v,NULL,sizeof flash));
 assert(!memcmp(&saved,&v,sizeof v));
 fixture();put32(flash+25,0x38000);assert(ec_version_load_ro(&v,flash,sizeof flash)&&v.loaded==0x38000);
 puts("EC RO image loading, version state, retained replies and atomic rejection passed");return 0;
}
