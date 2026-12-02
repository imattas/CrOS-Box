#include "ec_pd_power.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
 struct ec_pd_power p;ec_pd_power_init(&p);struct ec_packet_reply r;uint8_t port;
 assert(sizeof p.supplier/sizeof p.supplier[0]==9);
 assert(p.selected_port==-1&&p.selected_supplier==-1);
 for(port=0;port<2;port++){
  assert(p.port[port].rp==1&&!p.port[port].connected);
  for(unsigned rp=0;rp<3;rp++)for(unsigned cap=0;cap<3;cap++)for(unsigned connected=0;connected<2;connected++)for(unsigned source=0;source<2;source++){
   p.port[port].rp=(uint8_t)rp;p.port[port].capability=(uint8_t)cap;p.port[port].connected=connected!=0;p.port[port].source=source!=0;
   struct ec_pd_power saved=p;memset(&r,0x5a,sizeof r);
   assert(ec_pd_power_command(&p,0x103,0,&port,1,&r)&&!r.result&&r.size==16);
   unsigned current=rp==0?500:rp==1?1500:3000;
   assert(r.data[0]==(connected&&source?1:0)&&r.data[1]==0&&r.data[2]==(cap==1)&&r.data[3]==0x5a);
   assert(r.data[4]==0&&r.data[5]==0&&r.data[6]==(connected&&source?0x88:0)&&r.data[7]==(connected&&source?0x13:0));
   assert(r.data[8]==(uint8_t)current&&r.data[9]==current/256&&r.data[10]==0x5a&&r.data[11]==0x5a);
   for(unsigned i=12;i<16;i++)assert(!r.data[i]);for(unsigned i=16;i<248;i++)assert(r.data[i]==0x5a);
   assert(!memcmp(&p,&saved,sizeof p));
  }
 }
 ec_pd_power_init(&p);port=0;memset(&r,0x5a,sizeof r);struct ec_packet_reply old=r;
 p.supplier[2][0].current=100;p.supplier[2][0].voltage=5000;
 assert(!ec_pd_power_command(&p,0x103,0,&port,1,&r)&&!memcmp(&r,&old,sizeof r));
 ec_pd_power_init(&p);p.selected_port=0;p.selected_supplier=2;
 assert(!ec_pd_power_command(&p,0x103,0,&port,1,&r));
 ec_pd_power_init(&p);p.port[0].rp=3;assert(!ec_pd_power_command(&p,0x103,0,&port,1,&r));
 ec_pd_power_init(&p);p.port[0].capability=3;assert(!ec_pd_power_command(&p,0x103,0,&port,1,&r));
 ec_pd_power_init(&p);port=255;assert(!ec_pd_power_command(&p,0x103,0,&port,1,&r));
 for(unsigned q=2;q<255;q++){port=(uint8_t)q;assert(!ec_pd_power_command(&p,0x103,0,&port,1,&r));}
 port=0;assert(!ec_pd_power_command(&p,0x103,0,NULL,0,&r));assert(!ec_pd_power_command(&p,0x104,0,&port,1,&r));
 assert(!ec_pd_power_command(NULL,0x103,0,&port,1,&r));assert(!ec_pd_power_command(&p,0x103,0,&port,249,&r));
 assert(!memcmp(&r,&old,sizeof r));
 for(unsigned v=1;v<256;v++)assert(ec_pd_power_command(&p,0x103,(uint8_t)v,NULL,0,&r)&&r.result==6&&!r.size);
 ec_pd_power_init(&p);assert(p.port[0].rp==1&&p.supplier[0][0].current==-1&&p.supplier[0][0].voltage==-1);
 puts("EC PD power no-supplier roles, Rp, retained bytes, cold state and explicit charging rejection passed");return 0;
}
