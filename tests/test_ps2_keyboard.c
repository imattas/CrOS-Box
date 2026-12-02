#include "ps2_keyboard.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static bool level;static unsigned edges;
static void irq(void *p,bool l){(void)p;if(l&&!level)edges++;level=l;}
static uint8_t read_data(struct ps2_keyboard *k){uint8_t v;assert(ps2_keyboard_read(k,0x60,&v));return v;}
int main(void){
 struct ps2_keyboard k;ps2_keyboard_init(&k,irq,NULL);uint8_t v=0;
 assert(ps2_keyboard_read(&k,0x64,&v)&&!(v&3));
 assert(ps2_keyboard_write(&k,0x64,0x20));assert(read_data(&k)==0x24);
 assert(ps2_keyboard_write(&k,0x64,0x60));assert(ps2_keyboard_write(&k,0x60,0x25));
 assert(ps2_keyboard_write(&k,0x60,0xf2));assert(level);assert(read_data(&k)==0xfa);assert(read_data(&k)==0xab);assert(read_data(&k)==0x83);assert(!level&&edges==3);
 assert(ps2_keyboard_write(&k,0x64,0x20));assert(read_data(&k)==0x25);
 assert(ps2_keyboard_write(&k,0x60,0xfe));assert(read_data(&k)==0x83);
 assert(ps2_keyboard_key(&k,0x1c,false,true,true,0));assert(read_data(&k)==0x1c);
 assert(ps2_keyboard_key(&k,0x1c,false,false,true,1));assert(read_data(&k)==0xf0);assert(read_data(&k)==0x1c);
 assert(ps2_keyboard_write(&k,0x60,0xed));assert(read_data(&k)==0xfa);assert(ps2_keyboard_write(&k,0x60,5));assert(k.leds==5&&read_data(&k)==0xfa);
 assert(ps2_keyboard_write(&k,0x60,0xf3));assert(read_data(&k)==0xfa);assert(ps2_keyboard_write(&k,0x60,0));assert(read_data(&k)==0xfa);
 assert(ps2_keyboard_key(&k,0x1c,false,true,true,100));assert(read_data(&k)==0x1c);
 assert(ps2_keyboard_write(&k,0x60,0xed));assert(read_data(&k)==0xfa);assert(ps2_keyboard_write(&k,0x60,5));assert(read_data(&k)==0xfa);assert(k.repeat==0x1c);
 assert(ps2_keyboard_tick(&k,250000099));assert(k.count==0);assert(ps2_keyboard_tick(&k,250000100));assert(read_data(&k)==0x1c);
 assert(ps2_keyboard_key(&k,0x1c,false,false,true,250000101));read_data(&k);read_data(&k);
 assert(ps2_keyboard_write(&k,0x64,0xad));assert(!ps2_keyboard_key(&k,0x1c,false,true,true,0));assert(k.count==0);
 assert(ps2_keyboard_write(&k,0x64,0xae));assert(ps2_keyboard_key(&k,0x1c,false,false,true,0));assert(k.count==0);
 struct ps2_keyboard save=k;assert(!ps2_keyboard_write(&k,0x64,0xd4));assert(!memcmp(&save,&k,sizeof k));
 assert(ps2_keyboard_write(&k,0x64,0x60));save=k;assert(!ps2_keyboard_write(&k,0x60,0x64));assert(!memcmp(&save,&k,sizeof k));
 ps2_keyboard_init(&k,irq,NULL);for(unsigned i=0;i<16;i++)assert(ps2_keyboard_write(&k,0x64,0x20));save=k;
 assert(!ps2_keyboard_write(&k,0x64,0x20));assert(!memcmp(&save,&k,sizeof k));
 for(unsigned i=0;i<16;i++)assert(read_data(&k)==0x24);
 assert(ps2_keyboard_write(&k,0x60,0xff));assert(!k.scanning&&k.count==1);assert(read_data(&k)==0xfa);
 assert(!k.scanning&&!k.count);assert(ps2_keyboard_tick(&k,399999999));assert(!k.scanning&&!k.count);
 assert(ps2_keyboard_tick(&k,400000000));assert(k.scanning&&k.count==1);assert(read_data(&k)==0xaa);assert(k.leds==0&&k.rate==0x2b);
 k.leds=3;assert(ps2_keyboard_write(&k,0x60,0xf6));assert(read_data(&k)==0xfa&&k.leds==3);
 assert(ps2_keyboard_write(&k,0x60,0xf5));assert(read_data(&k)==0xfa&&!k.scanning);
 assert(ps2_keyboard_key(&k,0x1c,false,true,true,0));assert(!k.count);
 assert(ps2_keyboard_write(&k,0x60,0xf4));assert(read_data(&k)==0xfa&&k.scanning);
 assert(ps2_keyboard_key(&k,0x75,true,true,false,0));assert(read_data(&k)==0xe0&&read_data(&k)==0x75);
 assert(ps2_keyboard_key(&k,0x75,true,false,false,0));assert(read_data(&k)==0xe0&&read_data(&k)==0xf0&&read_data(&k)==0x75);
 assert(!ps2_keyboard_key(&k,0,false,true,false,0));assert(!ps2_keyboard_read(&k,0x61,&v));
 ps2_keyboard_init(&k,irq,NULL);
 assert(ps2_keyboard_write(&k,0x60,0xf2)&&!level);
 assert(ps2_keyboard_write(&k,0x64,0x60));assert(ps2_keyboard_write(&k,0x60,0x25)&&level);
 assert(read_data(&k)==0xfa&&read_data(&k)==0xab&&read_data(&k)==0x83&&!level);
 for(unsigned i=0;i<50;i++){assert(ps2_keyboard_write(&k,0x60,0xee));assert(read_data(&k)==0xee);}
 assert(ps2_keyboard_write(&k,0x60,0xf0));assert(read_data(&k)==0xfa);
 save=k;assert(!ps2_keyboard_write(&k,0x60,3));assert(!memcmp(&save,&k,sizeof k));
 assert(ps2_keyboard_write(&k,0x60,0));assert(read_data(&k)==0xfa&&read_data(&k)==2);
 for(unsigned i=0;i<15;i++)assert(ps2_keyboard_write(&k,0x64,0x20));
 save=k;assert(!ps2_keyboard_key(&k,0x75,true,true,false,0));assert(!memcmp(&save,&k,sizeof k));
 assert(!ps2_keyboard_write(&k,0x60,0xf4));assert(!memcmp(&save,&k,sizeof k));
 puts("PS/2 commands, IRQ edges, make/break, repeat, disable, bounds and reset passed");
}
