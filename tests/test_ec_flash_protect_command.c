#include "ec_read_commands.h"
#include <assert.h>
#include <stdio.h>
static bool no_read(void *ctx,uint32_t off,uint8_t *out,size_t n){(void)ctx;(void)off;(void)out;(void)n;return false;}
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t get32(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
int main(void){
 struct ec_flash_protect p;ec_flash_protect_init(&p,true,0);
 struct ec_read_backend b={no_read,NULL,&p};struct ec_packet_reply r;uint8_t q[8];
 put32(q,0);put32(q+4,0);assert(ec_read_commands(&b,0x15,0,q,8,&r));
 assert(!r.result&&r.size==12&&(get32(r.data)&EC_FP_GPIO));
 put32(q,EC_FP_ALL_NOW);put32(q+4,EC_FP_ALL_NOW);assert(ec_read_commands(&b,0x15,1,q,8,&r));
 assert(!r.result&&(get32(r.data)&EC_FP_ALL_NOW));
 put32(q,EC_FP_ALL_NOW);put32(q+4,0);assert(!ec_read_commands(&b,0x15,0,q,8,&r));
 assert(!ec_read_commands(&b,0x15,2,q,8,&r));
 puts("EC FLASH_PROTECT command response and unsupported-state rejection passed");
}
