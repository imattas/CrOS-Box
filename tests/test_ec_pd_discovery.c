#include "ec_pd_discovery.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
 struct ec_pd_discovery d;ec_pd_discovery_init(&d);uint8_t p=0;struct ec_packet_reply r;
 for(unsigned port=0;port<2;port++)for(unsigned vid=0;vid<2;vid++)for(unsigned type=0;type<8;type++){
  p=(uint8_t)port;d.identity[port][0]=(type<<27)|(vid?0x18d1:0);d.identity[port][2]=0xbeef1234;
  struct ec_pd_discovery saved=d;memset(&r,0x5a,sizeof r);
  assert(ec_pd_discovery_command(&d,0x113,0,&p,1,&r)&&!r.result&&r.size==5);
  assert(r.data[0]==(vid?0xd1:0)&&r.data[1]==(vid?0x18:0)&&r.data[4]==type);
  assert(r.data[2]==(vid?0xef:0x5a)&&r.data[3]==(vid?0xbe:0x5a));
  for(unsigned i=5;i<248;i++)assert(r.data[i]==0x5a);assert(!memcmp(&saved,&d,sizeof d));
 }
 for(unsigned port=2;port<256;port++){p=(uint8_t)port;assert(ec_pd_discovery_command(&d,0x113,0,&p,1,&r)&&r.result==3&&!r.size);}
 for(unsigned v=1;v<256;v++)assert(ec_pd_discovery_command(&d,0x113,(uint8_t)v,NULL,0,&r)&&r.result==6&&!r.size);
 struct ec_packet_reply old=r;assert(!ec_pd_discovery_command(&d,0x113,0,NULL,0,&r));assert(!ec_pd_discovery_command(&d,0x114,0,&p,1,&r));assert(!memcmp(&old,&r,sizeof r));
 ec_pd_discovery_init(&d);for(unsigned i=0;i<2;i++)for(unsigned j=0;j<3;j++)assert(!d.identity[i][j]);
 puts("EC PD discovery identity extraction, retained absent PID, invalid ports and versions passed");return 0;
}
