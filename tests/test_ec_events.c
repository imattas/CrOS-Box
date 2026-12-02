#include "ec_events.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t get32(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
int main(void){
 struct ec_events e;ec_events_init(&e);struct ec_packet_reply r;
 const uint16_t gets[]={0x88,0x89,0x8d},sets[]={0x8a,0x8b,0x8e};
 for(unsigned i=0;i<3;i++){
  assert(ec_event_commands(&e,gets[i],0,NULL,0,&r)&&!r.result&&r.size==4&&!get32(r.data));
  for(unsigned j=0;j<64;j++){
   uint32_t mask=0x12345678u*j;uint8_t p[4];for(unsigned k=0;k<4;k++)p[k]=(uint8_t)(mask>>(k*8));
   assert(ec_event_commands(&e,sets[i],0,p,4,&r)&&!r.result&&!r.size);
   assert(ec_event_commands(&e,gets[i],0,NULL,0,&r)&&!r.result&&r.size==4&&get32(r.data)==mask);
  }
 }
 ec_events_init(&e);assert(ec_events_set_pending(&e,0x2000));assert(e.pending==0x2000);
 uint8_t unrelated[]={1,0,0,0},ready[]={0,0x20,0,0};
 assert(ec_event_commands(&e,0x8e,0,unrelated,4,&r)&&!r.result);
 struct ec_events saved=e;memset(&r,0x5a,sizeof r);struct ec_packet_reply old=r;
 for(unsigned i=0;i<3;i++){
  assert(!ec_event_commands(&e,sets[i],0,ready,4,&r)&&!memcmp(&e,&saved,sizeof e)&&!memcmp(&r,&old,sizeof r));
  assert(!ec_event_commands(&e,sets[i],0,ready,3,&r)&&!memcmp(&e,&saved,sizeof e)&&!memcmp(&r,&old,sizeof r));
 }
 assert(!ec_events_set_pending(&e,0x2001)&&!memcmp(&e,&saved,sizeof e));
 assert(ec_events_set_pending(&e,0x2000)&&!memcmp(&e,&saved,sizeof e));
 assert(!ec_event_commands(&e,0x8c,0,ready,4,&r)&&!memcmp(&r,&old,sizeof r));
 assert(!ec_event_commands(&e,0x8e,0,NULL,4,&r)&&!memcmp(&r,&old,sizeof r));
 assert(ec_event_commands(&e,0x8e,1,NULL,0,&r)&&r.result==6&&!r.size&&!memcmp(&e,&saved,sizeof e));
 assert(!ec_event_commands(NULL,0x8d,0,NULL,0,&r));assert(!ec_event_commands(&e,0x8d,0,NULL,0,NULL));
 assert(!ec_event_commands(&e,0x8e,0,ready,249,&r));
 assert(ec_events_set_pending(&e,0));assert(ec_event_commands(&e,0x8e,0,ready,4,&r));
 assert(ec_event_commands(&e,0x8d,0,NULL,0,&r)&&get32(r.data)==0x2000);
 ec_events_init(&e);assert(!e.pending&&!e.mask[0]&&!e.mask[1]&&!e.mask[2]);
 assert(ec_event_command_known(0x67));
 assert(ec_events_set_pending(&e,0x2000)); /* Host events are not MKBP events. */
 for(unsigned v=0;v<256;v++) {
  assert(ec_event_commands(&e,0x67,(uint8_t)v,NULL,0,&r));
  assert(r.result==(v?6:9)&&!r.size&&e.pending==0x2000&&!e.mkbp_pending);
 }
 for(unsigned bit=0;bit<32;bit++) {
  e.mkbp_pending=1u<<bit;saved=e;memset(&r,0x5a,sizeof r);old=r;
  assert(!ec_event_commands(&e,0x67,0,NULL,0,&r));
  assert(!memcmp(&e,&saved,sizeof e)&&!memcmp(&r,&old,sizeof r));
 }
 ec_events_init(&e);assert(!e.mkbp_pending);
 puts("EC real mask storage, cold reset, pending events and notification-required rejection passed");return 0;
}
