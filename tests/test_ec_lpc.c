#include "ec_lpc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned calls;
static bool implemented=true;
static bool partial;
static uint16_t result;
static bool dispatch(void *ctx,uint16_t cmd,uint8_t version,const uint8_t *data,size_t n,struct ec_packet_reply *r){
 assert(ctx==&calls);calls++;if(!implemented)return false;
 assert(cmd==1&&version==0&&n==4);r->result=result;r->size=4;
 if(partial)r->data[0]=0x42;else memcpy(r->data,data,4);return true;
}
static uint8_t read(struct ec_lpc *e,uint16_t p){uint8_t b=0;assert(ec_lpc_read(e,p,&b));return b;}
static void submit_packet(struct ec_lpc *e,bool bad_checksum){
 uint8_t p[12]={3,0,1,0,0,0,4,0,1,2,3,4},sum=0;for(unsigned i=0;i<12;i++)sum+=p[i];p[1]=(uint8_t)(-sum+bad_checksum);
 for(unsigned i=0;i<12;i++)assert(ec_lpc_write(e,(uint16_t)(0x800+i),p[i]));
 assert(ec_lpc_write(e,0x204,0xda));
}
static void submit(struct ec_lpc *e){submit_packet(e,false);}
int main(void){
 struct ec_lpc e;ec_lpc_init(&e,dispatch,&calls);
 assert(read(&e,0x204)==0&&read(&e,0x920)=='E'&&read(&e,0x921)=='C'&&read(&e,0x922)==1);
 assert(read(&e,0x926)==1&&read(&e,0x927)==3);
 uint8_t b=0x55;assert(!ec_lpc_read(&e,0x900,&b)&&b==0x55);
 assert(!ec_lpc_read(&e,0x200,&b));assert(!ec_lpc_write(&e,0x200,0));assert(!ec_lpc_write(&e,0x204,0x01));
 /* Original MEC-first probe accesses direct packet storage, then falls back. */
 assert(ec_lpc_write(&e,0x802,0x20)&&ec_lpc_write(&e,0x803,1));assert(read(&e,0x804)==0&&read(&e,0x805)==0);
 submit(&e);assert(read(&e,0x204)==0x0a&&!calls);
 for(unsigned i=0;i<100;i++)assert(read(&e,0x204)==0x0a&&!calls);
 assert(!ec_lpc_write(&e,0x800,0)&&!ec_lpc_write(&e,0x204,0xda));
 assert(ec_lpc_step(&e));assert(read(&e,0x204)==0x0c&&!calls);
 assert(ec_lpc_step(&e));assert(read(&e,0x204)==9&&calls==1);
 assert(!ec_lpc_write(&e,0x204,0xda));assert(read(&e,0x200)==0&&read(&e,0x204)==8);
 assert(read(&e,0x800)==3&&read(&e,0x808)==1&&read(&e,0x80b)==4);
 uint8_t sum=0;for(unsigned i=0;i<12;i++)sum+=read(&e,(uint16_t)(0x800+i));assert(!sum);
 assert(!ec_lpc_read(&e,0x200,&b));
 implemented=false;submit(&e);assert(ec_lpc_step(&e));struct ec_lpc saved=e;
 assert(!ec_lpc_step(&e));assert(!memcmp(&e,&saved,sizeof e)&&read(&e,0x204)==12);
 ec_lpc_init(&e,dispatch,&calls);assert(read(&e,0x204)==0&&read(&e,0x800)==0);
 implemented=true;submit_packet(&e,true);
 assert(ec_lpc_step(&e)&&ec_lpc_step(&e));assert(read(&e,0x200)==7);
 assert(!ec_lpc_read(&e,0x7ff,&b)&&!ec_lpc_read(&e,0xa00,&b));
 assert(!ec_lpc_write(&e,0x900,0));
 for(unsigned i=0;i<2;i++) {
  ec_lpc_init(&e,dispatch,&calls);result=i?256:8;submit(&e);assert(ec_lpc_step(&e));saved=e;
  assert(!ec_lpc_step(&e)&&!memcmp(&saved,&e,sizeof e));
 }
 struct ec_events events={.pending=0x12345678};e.events=&events;
 for(unsigned i=0;i<4;i++)assert(read(&e,(uint16_t)(0x934+i))==(uint8_t)(events.pending>>(8*i)));
 events.pending=0x2000;assert(read(&e,0x935)==0x20);
 assert(!ec_lpc_write(&e,0x934,0));ec_lpc_init(&e,dispatch,&calls);assert(!ec_lpc_read(&e,0x934,&b));
 result=0;partial=true;submit(&e);assert(ec_lpc_step(&e)&&ec_lpc_step(&e));
 assert(read(&e,0x200)==0&&read(&e,0x808)==0x42);
 assert(read(&e,0x809)==2&&read(&e,0x80a)==3&&read(&e,0x80b)==4);
 ec_lpc_init(&e,dispatch,&calls);partial=false;
 struct ec_motion motion={0};e.motion=&motion;assert(read(&e,0x990)==0);
 motion.status=0x80;assert(read(&e,0x990)==0x80);
 assert(!ec_lpc_write(&e,0x990,0)&&motion.status==0x80);
 assert(!ec_lpc_read(&e,0x98f,&b)&&!ec_lpc_read(&e,0x991,&b));
 submit(&e);assert(read(&e,0x990)==0x80); /* Shared status is independent of packet busy. */
 ec_lpc_init(&e,dispatch,&calls);assert(!ec_lpc_read(&e,0x990,&b));
 puts("LPC pending/processing/publication/acknowledgement tests passed");return 0;
}
