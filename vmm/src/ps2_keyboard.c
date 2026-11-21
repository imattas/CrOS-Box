#include "ps2_keyboard.h"
#include <string.h>
#include <stddef.h>
static void signal(struct ps2_keyboard *k){
 bool aux=k->count&&k->aux_byte[k->head];
 if(k->irq)k->irq(k->context,k->count&&!aux&&(k->ctr&1));
 if(k->aux_irq)k->aux_irq(k->aux_context,aux&&(k->ctr&2));
}
static bool put(struct ps2_keyboard *k,uint8_t b){if(k->count==16)return false;unsigned slot=(k->head+k->count++)%16;k->queue[slot]=b;k->keyboard_byte[slot]=true;k->aux_byte[slot]=false;return true;}
static bool control(struct ps2_keyboard *k,uint8_t b){unsigned slot=(k->head+k->count)%16;if(!put(k,b))return false;k->keyboard_byte[slot]=false;return true;}
static bool aux_put(struct ps2_keyboard *k,uint8_t b){unsigned slot=(k->head+k->count)%16;if(!control(k,b))return false;k->aux_byte[slot]=true;return true;}
static void defaults(struct ps2_keyboard *k){k->leds=0;k->rate=0x2b;k->repeat=0;k->due=0;memset(k->held,0,sizeof k->held);}
void ps2_keyboard_init(struct ps2_keyboard *k,void (*irq)(void *,bool),void *ctx){
 memset(k,0,sizeof *k);k->ctr=0x24;k->scanning=true;k->irq=irq;k->context=ctx;defaults(k);signal(k);
}
bool ps2_keyboard_attach_aux(struct ps2_keyboard *k,void (*irq)(void *,bool),void *ctx){
 if(!k||k->aux_attached||k->count||k->pending||k->kbd_pending||k->bat_pending||k->reset_ack||(k->ctr&8))return false;
 k->aux_attached=true;k->aux_irq=irq;k->aux_context=ctx;signal(k);return true;
}
bool ps2_keyboard_aux_receive(struct ps2_keyboard *k,uint8_t b){
 if(!k||!k->aux_attached||k->aux_tx_pending||(k->ctr&0x20)||!aux_put(k,b))return false;
 signal(k);return true;
}
bool ps2_keyboard_aux_take(struct ps2_keyboard *k,uint8_t *out){
 if(!k||!out||!k->aux_attached||!k->aux_tx_pending)return false;
 *out=k->aux_tx;k->aux_tx_pending=false;return true;
}
void ps2_keyboard_reset(struct ps2_keyboard *k){
 if(!k)return;
 void (*irq)(void *,bool)=k->irq;void *ctx=k->context;
 bool attached=k->aux_attached;void (*aux_irq)(void *,bool)=k->aux_irq;void *aux_ctx=k->aux_context;
 if(aux_irq)aux_irq(aux_ctx,false);
 ps2_keyboard_init(k,irq,ctx);
 if(attached){k->aux_attached=true;k->aux_irq=aux_irq;k->aux_context=aux_ctx;signal(k);}
}
bool ps2_keyboard_read(struct ps2_keyboard *k,uint16_t port,uint8_t *out){
 if(!k||!out)return false;
 if(port==0x64){*out=(uint8_t)(0x10|(k->ctr&4)|(k->command?8:0)|(k->count?1:0)|
   (k->count&&k->aux_byte[k->head]?0x20:0)|(k->aux_tx_pending?2:0));return true;}
 if(port!=0x60)return false;
 bool reset=k->count&&k->keyboard_byte[k->head]&&k->reset_ack;
 if(reset&&k->clock>UINT64_MAX-400000000)return false;
 if(k->count){if(k->irq)k->irq(k->context,false);if(k->aux_irq)k->aux_irq(k->aux_context,false);k->last=k->queue[k->head];if(k->keyboard_byte[k->head]){k->last_keyboard=k->last;k->last_keyboard_valid=true;}k->head=(k->head+1)%16;k->count--;
  if(reset){k->reset_ack=false;defaults(k);k->bat_pending=true;k->bat_due=k->clock+400000000;}signal(k);}
 *out=k->last;return true;
}
bool ps2_keyboard_write(struct ps2_keyboard *k,uint16_t port,uint8_t b){
 if(!k||(port!=0x60&&port!=0x64))return false;
 if(k->aux_tx_pending)return false;
 bool controller_data=k->pending==0x60||k->pending==0xd3||k->pending==0xd4;
 if(k->bat_pending&&port==0x60&&!controller_data)return false;
 if(port==0x60&&!controller_data){
  if(k->reset_ack)return false;
  for(unsigned i=0;i<k->count;i++){
   unsigned slot=(k->head+i)%16;
   if(!k->keyboard_byte[slot]&&!k->aux_byte[slot])return false;
   /* These commands flush device output, not bytes already published by the
    * controller. Cancellation of outstanding keyboard output is unsupported. */
   if(!k->kbd_pending&&k->keyboard_byte[slot]&&
      (b==0xf0||b==0xf4||b==0xf5||b==0xf6||b==0xff))return false;
  }
 }
 struct ps2_keyboard n=*k;n.command=port==0x64;
 if(port==0x64){
  if(n.pending)return false;
  switch(b){
  case 0x20:if(!control(&n,n.ctr))return false;break;
  case 0x60:n.pending=0x60;break;
  case 0xaa:if(!control(&n,0x55))return false;n.ctr|=4;break;
  case 0xab:if(!control(&n,0))return false;break;
  case 0xad:n.ctr|=0x10;break;
  case 0xae:n.ctr&=~0x10;break;
  case 0xa7:if(!n.aux_attached)return false;n.ctr|=0x20;break;
  case 0xa8:if(!n.aux_attached)return false;n.ctr&=~0x20;break;
  case 0xd3:if(!n.aux_attached)return false;n.pending=b;break;
  case 0xd4:if(!n.aux_attached||(n.ctr&0x20))return false;n.pending=b;break;
  default:return false;
  }
 }else if(n.pending){
  uint8_t p=n.pending;n.pending=0;
  if(p==0x60){if(n.aux_attached ? (b&~0x37) : ((b&~0x3d)||!(b&0x20)))return false;n.ctr=b;}
  else if(p==0xd3){if(!aux_put(&n,b))return false;}
  else if(p==0xd4){n.aux_tx=b;n.aux_tx_pending=true;}
  else return false;
 }else if(n.kbd_pending){
  uint8_t p=n.kbd_pending;n.kbd_pending=0;
  if(p==0xed){if(b&~7)return false;n.leds=b;if(!put(&n,0xfa))return false;}
  else if(p==0xf3){if(b&0x80)return false;n.rate=b;n.repeat=0;if(!put(&n,0xfa))return false;}
  else if(p==0xf0){if(b!=0&&b!=2)return false;if(!put(&n,0xfa)||(b==0&&!put(&n,2)))return false;}
  else return false;
 }else{
  if(n.ctr&0x10)return false;
  switch(b){
  case 0xed:case 0xf0:case 0xf3:if(b==0xf3&&n.repeat)return false;n.kbd_pending=b;if(b==0xf0)n.repeat=0;if(!put(&n,0xfa))return false;break;
  case 0xf2:if(!put(&n,0xfa)||!put(&n,0xab)||!put(&n,0x83))return false;break;
  case 0xf4:n.scanning=true;n.repeat=0;if(!put(&n,0xfa))return false;break;
  case 0xf5:case 0xf6:{uint8_t leds=n.leds;defaults(&n);n.leds=leds;n.scanning=b==0xf6;if(!put(&n,0xfa))return false;break;}
  case 0xff:n.scanning=false;n.reset_ack=true;if(!put(&n,0xfa))return false;break;
  case 0xee:if(!put(&n,0xee))return false;break;
  case 0xfe:if(!n.last_keyboard_valid||!put(&n,n.last_keyboard))return false;break;
  default:return false;
  }
 }
 *k=n;signal(k);return true;
}
static bool scan(struct ps2_keyboard *k,uint8_t code,bool ext,bool down){
 return (!ext||put(k,0xe0))&&(down||put(k,0xf0))&&put(k,code);
}
bool ps2_keyboard_key(struct ps2_keyboard *k,uint8_t code,bool ext,bool down,bool repeat,uint64_t now){
 if(!k||!code||code>0x83)return false;
 if(!k->scanning)return true;
 if(k->kbd_pending)return false; /* Keyboard parameter waits suspend scanning. */
 if(k->ctr&0x10)return false; /* Clock-inhibited device buffering is not implemented. */
 unsigned index=code+(ext?256:0);
 if(k->held[index]==down)return true;
 struct ps2_keyboard n=*k;if(!scan(&n,code,ext,down))return false;
 n.held[index]=down;
 if(down&&repeat){uint64_t delay=(uint64_t)(1+((n.rate>>5)&3))*250000000;if(now>UINT64_MAX-delay)return false;n.repeat=index;n.due=now+delay;}
 else if(!down&&n.repeat==index)n.repeat=0;
 *k=n;signal(k);return true;
}
bool ps2_keyboard_tick(struct ps2_keyboard *k,uint64_t now){
 if(!k||now<k->clock)return false;
 struct ps2_keyboard n=*k;n.clock=now;
 if(n.bat_pending&&now>=n.bat_due){if(!put(&n,0xaa))return false;n.bat_pending=false;n.scanning=true;*k=n;signal(k);return true;}
 if(!n.repeat||!n.scanning||n.kbd_pending||(n.ctr&0x10)||now<n.due){*k=n;return true;}
 if(!scan(&n,(uint8_t)n.repeat,n.repeat>=256,true))return false;
 uint64_t interval=(uint64_t)(8+(n.rate&7))*(1u<<((n.rate>>3)&3))*1000000000/240;
 if(now>UINT64_MAX-interval)return false;n.due=now+interval;*k=n;signal(k);return true;
}
