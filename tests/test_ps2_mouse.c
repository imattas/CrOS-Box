#include "ps2_mouse.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
static void byte(struct ps2_mouse *m,uint8_t expected){uint8_t b=0xcc;assert(ps2_mouse_peek(m,&b)&&b==expected);assert(ps2_mouse_take(m,&b)&&b==expected);}
int main(void){
 struct ps2_mouse m,saved;ps2_mouse_init(&m);assert(m.rate==100&&!m.enabled);
 assert(ps2_mouse_command(&m,0xf2));byte(&m,0xfa);byte(&m,0);
 assert(ps2_mouse_command(&m,0xf4));byte(&m,0xfa);
 assert(ps2_mouse_motion(&m,10,-20,5));assert(ps2_mouse_tick(&m,9999999)&&!m.count);
 assert(ps2_mouse_tick(&m,10000000));byte(&m,0x2d);byte(&m,10);byte(&m,236);
 assert(ps2_mouse_command(&m,0xfe));byte(&m,0x2d);byte(&m,10);byte(&m,236);
 assert(ps2_mouse_tick(&m,20000000)&&!m.count);
 assert(ps2_mouse_motion(&m,0,0,0));assert(ps2_mouse_tick(&m,30000000));byte(&m,8);byte(&m,0);byte(&m,0);
 assert(ps2_mouse_command(&m,0xf5));byte(&m,0xfa);assert(ps2_mouse_motion(&m,25,25,0));
 assert(ps2_mouse_tick(&m,40000000)&&!m.count&&m.x==25);
 assert(ps2_mouse_command(&m,0xf4));byte(&m,0xfa);assert(m.x==0&&m.y==0);
 assert(ps2_mouse_command(&m,0xf3));byte(&m,0xfa);saved=m;
 assert(!ps2_mouse_command(&m,99)&&!memcmp(&m,&saved,sizeof m));
 assert(ps2_mouse_command(&m,200));byte(&m,0xfa);assert(m.rate==200);
 assert(ps2_mouse_motion(&m,-255,255,7));assert(ps2_mouse_tick(&m,45000000));byte(&m,0x1f);byte(&m,1);byte(&m,255);
 assert(ps2_mouse_command(&m,0xff));assert(m.resetting&&!m.enabled);
 assert(ps2_mouse_tick(&m,45000001)&&m.count==1);byte(&m,0xfa);
 assert(ps2_mouse_tick(&m,45000002));assert(!m.resetting&&m.rate==100&&!m.enabled);byte(&m,0xaa);byte(&m,0);
 saved=m;assert(!ps2_mouse_command(&m,0xe7)&&!memcmp(&m,&saved,sizeof m));
 assert(!ps2_mouse_motion(&m,INT_MAX,0,0)&&!memcmp(&m,&saved,sizeof m));
 assert(!ps2_mouse_motion(&m,0,INT_MIN,0)&&!memcmp(&m,&saved,sizeof m));
 assert(!ps2_mouse_motion(&m,0,0,8)&&!memcmp(&m,&saved,sizeof m));
 assert(!ps2_mouse_tick(&m,1)&&!memcmp(&m,&saved,sizeof m));
 assert(ps2_mouse_command(&m,0xf6));saved=m;assert(!ps2_mouse_command(&m,0xf2)&&!memcmp(&m,&saved,sizeof m));byte(&m,0xfa);
 uint8_t b=0xcc;assert(!ps2_mouse_take(&m,&b)&&b==0xcc);
 ps2_mouse_init(&m);saved=m;assert(!ps2_mouse_command(&m,0xfe)&&!memcmp(&m,&saved,sizeof m));
 const uint8_t rates[]={10,20,40,60,80,100,200};
 for(unsigned i=0;i<sizeof rates;i++){
  ps2_mouse_init(&m);assert(ps2_mouse_command(&m,0xf3));byte(&m,0xfa);
  assert(ps2_mouse_command(&m,rates[i]));byte(&m,0xfa);assert(ps2_mouse_command(&m,0xf4));byte(&m,0xfa);
  assert(ps2_mouse_motion(&m,1,1,0));uint64_t due=UINT64_C(1000000000)/rates[i];
  assert(ps2_mouse_tick(&m,due-1)&&!m.count);assert(ps2_mouse_tick(&m,due));
  byte(&m,8);byte(&m,1);byte(&m,1);
 }
 ps2_mouse_init(&m);assert(ps2_mouse_tick(&m,UINT64_MAX));saved=m;
 assert(!ps2_mouse_command(&m,0xf4)&&!memcmp(&m,&saved,sizeof m));
 ps2_mouse_init(&m);assert(ps2_mouse_motion(&m,255,-255,3));saved=m;
 assert(!ps2_mouse_motion(&m,1,0,0)&&!memcmp(&m,&saved,sizeof m));
 assert(!ps2_mouse_motion(&m,0,-1,0)&&!memcmp(&m,&saved,sizeof m));
 assert(ps2_mouse_command(&m,0xff));saved=m;
 assert(!ps2_mouse_motion(&m,0,0,0)&&!memcmp(&m,&saved,sizeof m));
 assert(!ps2_mouse_command(&m,0xf4)&&!memcmp(&m,&saved,sizeof m));
 puts("PS/2 mouse stream counters, packet ownership, commands, reset and failures passed");
}
