#include "ec_console.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct ec_packet_reply reply;
static void command(struct ec_console *c,unsigned cmd,unsigned version,unsigned sub){
 uint8_t p=(uint8_t)sub;memset(&reply,0x5a,sizeof reply);
 assert(ec_console_command(c,(uint16_t)cmd,(uint8_t)version,&p,1,&reply));
}
int main(void){
 struct ec_console c;ec_console_init(&c);
 command(&c,0x97,0,0);assert(!reply.result&&!reply.size);
 command(&c,0x98,0,0);assert(!reply.result&&!reply.size&&reply.data[0]==0x5a);
 assert(ec_console_putc(&c,'A')==0&&ec_console_putc(&c,'\n')==0);
 assert(c.head==3&&c.tail==0);assert(ec_console_drain(&c,3));
 command(&c,0x97,0,0);command(&c,0x98,1,1);
 assert(reply.size==4&&!memcmp(reply.data,"A\r\n",4));
 command(&c,0x98,1,1);assert(!reply.size);
 command(&c,0x98,0,0);assert(reply.size==4&&!memcmp(reply.data,"A\r\n",4));
 assert(ec_console_putc(&c,'B')==0);command(&c,0x97,0,0);command(&c,0x98,1,1);
 assert(reply.size==2&&!memcmp(reply.data,"B",2));
 ec_console_init(&c);
 for(unsigned i=0;i<1023;i++)assert(ec_console_putc(&c,'x')==0);
 struct ec_console saved=c;assert(ec_console_putc(&c,'z')==1&&!memcmp(&c,&saved,sizeof c));
 assert(!ec_console_drain(&c,1024)&&!memcmp(&c,&saved,sizeof c));
 assert(ec_console_drain(&c,1023));command(&c,0x97,0,0);
 unsigned total=0;do{command(&c,0x98,0,0);if(reply.size){assert(reply.size<=248&&reply.data[reply.size-1]==0);total+=(unsigned)reply.size-1;}}while(reply.size);
 assert(total==1023);
 /* Wrap and overwrite advances the recent-read retention cursor. */
 for(unsigned i=0;i<2050;i++){assert(ec_console_putc(&c,'q')==0);assert(ec_console_drain(&c,1));}
 command(&c,0x97,0,0);total=0;do{command(&c,0x98,1,1);if(reply.size)total+=(unsigned)reply.size-1;}while(reply.size);
 assert(total<=1023&&total>0);
 ec_console_init(&c);for(unsigned i=0;i<1022;i++)assert(ec_console_putc(&c,'x')==0);
 assert(ec_console_putc(&c,'\n')==1&&c.head==1023&&c.buf[1022]=='\r');
 command(&c,0x98,1,255);assert(reply.result==3&&!reply.size);
 for(unsigned v=2;v<256;v++){command(&c,0x98,v,0);assert(reply.result==6&&!reply.size);}
 command(&c,0x97,1,0);assert(reply.result==6);
 saved=c;struct ec_packet_reply old=reply;
 assert(!ec_console_command(&c,0x98,1,NULL,0,&reply));
 assert(!ec_console_command(&c,0x99,0,NULL,0,&reply));
 assert(!ec_console_command(&c,0x97,0,NULL,1,&reply));
 assert(!memcmp(&c,&saved,sizeof c)&&!memcmp(&reply,&old,sizeof reply));
 c.head=1024;saved=c;
 assert(ec_console_putc(&c,'a')==-1&&!ec_console_drain(&c,0));
 assert(!ec_console_command(&c,0x97,0,NULL,0,&reply)&&!memcmp(&c,&saved,sizeof c));
 ec_console_init(&c);command(&c,0x98,1,1);assert(!reply.size);
 puts("EC console snapshots, independent consumers, wrap, saturation, CRLF and rejection passed");
 return 0;
}
