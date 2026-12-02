#include "amd_stoney_sdma_ih_bridge.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct fixture { uint8_t ram[1024]; unsigned irq; };
static bool dma(void *p,uint64_t a,const void *v,size_t n){struct fixture*f=p;if(a>sizeof f->ram||n>sizeof f->ram-a)return false;memcpy(f->ram+a,v,n);return true;}
static bool irq(void *p){((struct fixture*)p)->irq++;return true;}
int main(void){
 struct fixture f={0}; struct amd_ih_transport t={0}; struct amd_ih_controller c={0};
 assert(amd_ih_transport_init(&t,256,256,768,0,0,&f,dma,irq));
 assert(amd_ih_controller_init(&c,&t));
 assert(amd_ih_controller_configure(&c,true,true,true,true)==AMD_IH_CONTROL_OK);
 struct amd_ih_event e={.timestamp=9,.source_data={1,2,3,4}};
 struct amd_stoney_sdma_ih_bridge b={0};
 assert(amd_stoney_sdma_ih_bridge_init(&b,&c,&e,4));
 assert(amd_stoney_sdma_ih_bridge_trap(&b,0x1234));
 uint32_t w0=(uint32_t)f.ram[256]|((uint32_t)f.ram[257]<<8)|((uint32_t)f.ram[258]<<16)|((uint32_t)f.ram[259]<<24);
 assert((w0&0xff)==0 && ((w0>>8)&0xff)==0xe0 && ((w0>>16)&0xff)==4);
 assert(f.irq==1 && c.pending);
 assert(amd_ih_controller_ack(&c,c.transport.wptr)==AMD_IH_CONTROL_OK);
 assert(!amd_stoney_sdma_ih_bridge_init(&b,&c,&e,16));
 puts("Stoney SDMA-v3 legacy IH route tests passed"); return 0;
}
