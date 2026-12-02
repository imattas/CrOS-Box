#include "ps2_mouse.h"
#include <string.h>
static void defaults(struct ps2_mouse *m){m->pending=0;m->rate=100;m->enabled=false;m->x=m->y=0;m->reported_buttons=0;m->next_sample=0;}
void ps2_mouse_init(struct ps2_mouse *m){memset(m,0,sizeof *m);defaults(m);}
static void reply(struct ps2_mouse *m,const uint8_t *p,unsigned n){
 memcpy(m->output,p,n);memcpy(m->packet,p,n);m->head=0;m->count=(uint8_t)n;m->packet_count=(uint8_t)n;
}
bool ps2_mouse_peek(const struct ps2_mouse *m,uint8_t *b){if(!m||!b||!m->count)return false;*b=m->output[m->head];return true;}
bool ps2_mouse_take(struct ps2_mouse *m,uint8_t *b){
 if(!ps2_mouse_peek(m,b))return false;
 m->head++;if(!--m->count){memcpy(m->last,m->packet,m->packet_count);m->last_count=m->packet_count;m->head=0;}
 return true;
}
bool ps2_mouse_command(struct ps2_mouse *m,uint8_t b){
 if(!m||m->count||m->resetting)return false;
 struct ps2_mouse n=*m;uint8_t p[4]={0xfa};unsigned bytes=1;
 if(n.pending){
  if(n.pending!=0xf3||(b!=10&&b!=20&&b!=40&&b!=60&&b!=80&&b!=100&&b!=200))return false;
  n.rate=b;n.pending=0;n.x=n.y=0;
  uint64_t interval=UINT64_C(1000000000)/n.rate;
  if(n.clock>UINT64_MAX-interval)return false;
  n.next_sample=n.clock+interval;
 }else switch(b){
 case 0xff:n.resetting=true;n.enabled=false;n.x=n.y=0;break;
 case 0xf6:defaults(&n);break;
 case 0xf5:n.enabled=false;n.x=n.y=0;break;
 case 0xf4:{uint64_t interval=UINT64_C(1000000000)/n.rate;
  if(n.clock>UINT64_MAX-interval)return false;
  n.next_sample=n.clock+interval;
  n.enabled=true;n.x=n.y=0;break;}
 case 0xf3:n.pending=b;break;
 case 0xf2:n.x=n.y=0;p[1]=0;bytes=2;break;
 case 0xe6:break; /* Only unscaled stream reporting is implemented. */
 case 0xfe:if(!n.last_count)return false;memcpy(p,n.last,n.last_count);bytes=n.last_count;break;
 default:return false;
 }
 reply(&n,p,bytes);*m=n;return true;
}
bool ps2_mouse_motion(struct ps2_mouse *m,int x,int y,uint8_t buttons){
 if(!m||buttons>7||m->resetting)return false;
 int64_t nx=(int64_t)m->x+x,ny=(int64_t)m->y+y;
 if(nx < -255||nx>255||ny < -255||ny>255)return false;
 m->x=(int)nx;m->y=(int)ny;m->buttons=buttons;return true;
}
bool ps2_mouse_tick(struct ps2_mouse *m,uint64_t now){
 if(!m||now<m->clock)return false;
 struct ps2_mouse n=*m;n.clock=now;
 if(n.resetting&&!n.count){
  /* Complete the actual modeled reset before publishing BAT and ID. */
  defaults(&n);n.resetting=false;const uint8_t bat[]={0xaa,0};reply(&n,bat,2);
 }else if(n.enabled&&!n.pending&&!n.count&&now>=n.next_sample){
  uint64_t interval=UINT64_C(1000000000)/n.rate;if(now>UINT64_MAX-interval)return false;
  n.next_sample=now+interval;
  if(n.x||n.y||n.buttons!=n.reported_buttons){
   uint8_t p[3]={(uint8_t)(8|n.buttons|(n.x<0?16:0)|(n.y<0?32:0)),(uint8_t)n.x,(uint8_t)n.y};
   reply(&n,p,3);n.x=n.y=0;n.reported_buttons=n.buttons;
  }
 }
 *m=n;return true;
}
