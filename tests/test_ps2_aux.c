#include "ps2_keyboard.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static bool klevel,alevel;static unsigned kedges,aedges;
static void ki(void *p,bool level){(void)p;if(level&&!klevel)kedges++;klevel=level;}
static void ai(void *p,bool level){(void)p;if(level&&!alevel)aedges++;alevel=level;}
static uint8_t read_port(struct ps2_keyboard *k,unsigned port){uint8_t b=0;assert(ps2_keyboard_read(k,(uint16_t)port,&b));return b;}
static void ctr(struct ps2_keyboard *k,uint8_t b){assert(ps2_keyboard_write(k,0x64,0x60));assert(ps2_keyboard_write(k,0x60,b));}
int main(void){
 struct ps2_keyboard k,saved;uint8_t b=0xcc;
 ps2_keyboard_init(&k,ki,NULL);
 assert(!ps2_keyboard_aux_receive(&k,0x55));
 assert(!ps2_keyboard_aux_take(&k,&b)&&b==0xcc);
 assert(ps2_keyboard_attach_aux(&k,ai,NULL));
 assert(!ps2_keyboard_attach_aux(&k,ai,NULL));
 saved=k;assert(!ps2_keyboard_write(&k,0x64,0xd4));assert(!memcmp(&k,&saved,sizeof k));
 assert(!ps2_keyboard_aux_receive(&k,0x55)); /* disabled clock */
 assert(ps2_keyboard_write(&k,0x64,0xa8));
 ctr(&k,7);assert(!klevel&&!alevel);
 /* Ordinary controller response uses IRQ1; D3 loopback uses IRQ12. */
 assert(ps2_keyboard_write(&k,0x64,0x20));
 assert(ps2_keyboard_write(&k,0x64,0xd3));assert(ps2_keyboard_write(&k,0x60,0x5a));
 assert(klevel&&!alevel&&!(read_port(&k,0x64)&0x20));
 assert(read_port(&k,0x60)==7&&!klevel&&alevel);
 assert((read_port(&k,0x64)&0x21)==0x21);
 assert(read_port(&k,0x60)==0x5a&&!klevel&&!alevel);
 assert(ps2_keyboard_aux_receive(&k,0xa5)&&alevel);
 ctr(&k,5);assert(!alevel);ctr(&k,7);assert(alevel);
 assert(read_port(&k,0x60)==0xa5&&!alevel);
 /* D4 carries a real outgoing byte, not a fabricated device ACK. */
 assert(ps2_keyboard_write(&k,0x64,0xd4));
 assert(ps2_keyboard_write(&k,0x60,0xf2));
 assert((read_port(&k,0x64)&3)==2&&!k.count);
 saved=k;assert(!ps2_keyboard_aux_receive(&k,0xfa));assert(!memcmp(&k,&saved,sizeof k));
 saved=k;assert(!ps2_keyboard_write(&k,0x64,0x20));assert(!memcmp(&k,&saved,sizeof k));
 assert(ps2_keyboard_aux_take(&k,&b)&&b==0xf2);
 assert(!(read_port(&k,0x64)&2));
 assert(!ps2_keyboard_aux_take(&k,&b)&&b==0xf2);
 assert(ps2_keyboard_aux_receive(&k,0xfa));assert(read_port(&k,0x60)==0xfa);
 assert(ps2_keyboard_aux_receive(&k,0));assert(read_port(&k,0x60)==0);
 /* Keyboard resend must never adopt an AUX byte. */
 assert(ps2_keyboard_write(&k,0x60,0xee));assert(read_port(&k,0x60)==0xee);
 assert(ps2_keyboard_aux_receive(&k,0x33));assert(read_port(&k,0x60)==0x33);
 assert(ps2_keyboard_write(&k,0x60,0xfe));assert(read_port(&k,0x60)==0xee);
 /* Keyboard defaults must preserve unrelated AUX output. */
 assert(ps2_keyboard_aux_receive(&k,0x44));
 assert(ps2_keyboard_write(&k,0x60,0xf4));
 assert(read_port(&k,0x60)==0x44&&read_port(&k,0x60)==0xfa);
 /* LED parameters belong to the keyboard, not to controller/AUX commands. */
 assert(ps2_keyboard_write(&k,0x60,0xed));assert(read_port(&k,0x60)==0xfa);
 assert(ps2_keyboard_write(&k,0x64,0x20));assert(read_port(&k,0x60)==7);
 assert(ps2_keyboard_write(&k,0x64,0xd3));assert(ps2_keyboard_write(&k,0x60,0x5a));
 assert(read_port(&k,0x60)==0x5a);
 assert(ps2_keyboard_write(&k,0x64,0xd4));assert(ps2_keyboard_write(&k,0x60,0xf2));
 assert(ps2_keyboard_aux_take(&k,&b)&&b==0xf2);
 assert(ps2_keyboard_aux_receive(&k,0xfa));
 assert(ps2_keyboard_write(&k,0x60,3)&&k.leds==3);
 assert(read_port(&k,0x60)==0xfa&&(read_port(&k,0x64)&0x20)==0);
 assert(read_port(&k,0x60)==0xfa);
 /* Ingress and loopback preserve bounds; ring wraps repeatedly. */
 for(unsigned n=0;n<64;n++){assert(ps2_keyboard_aux_receive(&k,(uint8_t)n));assert(read_port(&k,0x60)==n);}
 for(unsigned n=0;n<16;n++)assert(ps2_keyboard_aux_receive(&k,(uint8_t)n));
 saved=k;assert(!ps2_keyboard_aux_receive(&k,0xff));assert(!memcmp(&k,&saved,sizeof k));
 assert(ps2_keyboard_write(&k,0x64,0xd3));saved=k;
 assert(!ps2_keyboard_write(&k,0x60,0xff));assert(!memcmp(&k,&saved,sizeof k));
 assert(read_port(&k,0x60)==0);assert(ps2_keyboard_write(&k,0x60,0xff));
 for(unsigned n=1;n<16;n++)assert(read_port(&k,0x60)==n);
 assert(read_port(&k,0x60)==0xff);
 assert(ps2_keyboard_write(&k,0x64,0xa7));saved=k;
 assert(!ps2_keyboard_aux_receive(&k,1));assert(!memcmp(&k,&saved,sizeof k));
 /* Controller D3 works while the physical AUX clock is inhibited. */
 assert(ps2_keyboard_write(&k,0x64,0xd3));assert(ps2_keyboard_write(&k,0x60,0xa5));
 assert(read_port(&k,0x60)==0xa5);
 /* Clock inhibit gates new bytes, not output already delivered to the host. */
 assert(ps2_keyboard_write(&k,0x64,0xa8));
 assert(ps2_keyboard_aux_receive(&k,0x88)&&alevel);
 assert(ps2_keyboard_write(&k,0x64,0xa7)&&alevel);
 assert(read_port(&k,0x60)==0x88&&!alevel);
 ctr(&k,7);
 assert(ps2_keyboard_write(&k,0x60,0xff));
 assert(ps2_keyboard_aux_receive(&k,0x66));
 assert(read_port(&k,0x60)==0xfa&&k.bat_pending&&!k.reset_ack);
 ctr(&k,5);assert(k.bat_pending&&!alevel);ctr(&k,7);assert(k.bat_pending&&alevel);
 assert(read_port(&k,0x60)==0x66&&k.bat_pending);
 assert(ps2_keyboard_tick(&k,400000000));assert(read_port(&k,0x60)==0xaa);
 /* Owner reset discards queue/TX and deasserts both IRQs while
  * retaining the externally attached endpoint, not resetting that device. */
 assert(ps2_keyboard_aux_receive(&k,0x99)&&alevel);
 assert(ps2_keyboard_write(&k,0x64,0xd4));assert(ps2_keyboard_write(&k,0x60,0xff));
 ps2_keyboard_reset(&k);
 assert(k.aux_attached&&!k.aux_tx_pending&&!k.count&&!klevel&&!alevel&&k.ctr==0x24);
 assert(!ps2_keyboard_aux_take(&k,&b));
 assert(!ps2_keyboard_aux_receive(&k,0x55));
 ctr(&k,7);assert(ps2_keyboard_aux_receive(&k,0x12)&&alevel);assert(read_port(&k,0x60)==0x12);
 assert(ps2_keyboard_write(&k,0x64,0x60));saved=k;
 for(unsigned bad=0;bad<256;bad++)if(bad&(8|64|128)){
  assert(!ps2_keyboard_write(&k,0x60,(uint8_t)bad));assert(!memcmp(&saved,&k,sizeof k));
 }
 assert(ps2_keyboard_write(&k,0x60,7));
 ps2_keyboard_init(&k,ki,NULL);assert(!k.aux_attached&&!k.count);
 assert(!ps2_keyboard_write(&k,0x64,0xd3));
 assert(kedges&&aedges>60);
 puts("PS/2 AUX provenance, loopback, IRQ routing, output consumption and bounds passed");
}
