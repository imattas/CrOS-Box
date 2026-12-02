#include "amd_sdma_ih_bridge.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct fixture { uint8_t ram[1024]; unsigned writes,interrupts; bool fail_write,fail_irq; };
static bool write_dma(void *ctx,uint64_t a,const void *p,size_t n) {
    struct fixture *f=ctx;
    if(f->fail_write || a>sizeof f->ram || n>sizeof f->ram-a)return false;
    memcpy(f->ram+(size_t)a,p,n);f->writes++;return true;
}
static bool deliver(void *ctx) { struct fixture *f=ctx;if(f->fail_irq)return false;f->interrupts++;return true; }
static struct amd_ih_controller controller(struct fixture *f) {
    struct amd_ih_transport t={0};struct amd_ih_controller c={0};
    assert(amd_ih_transport_init(&t,256,256,768,0,0,f,write_dma,deliver));
    assert(amd_ih_controller_init(&c,&t));
    assert(amd_ih_controller_configure(&c,true,true,true,true)==AMD_IH_CONTROL_OK);
    return c;
}
int main(void) {
    struct fixture f={0};struct amd_ih_controller c=controller(&f);
    struct amd_ih_event e={.timestamp=7,.pasid=9,.source_data={1,2,3,4}};
    struct amd_sdma_ih_bridge b={0};
    assert(amd_sdma_ih_bridge_init(&b,&c,&e));
    assert(amd_sdma_ih_bridge_trap(&b,0x1234));
    assert(f.writes==2 && f.interrupts==1 && c.pending && c.transport.wptr==32);
    uint32_t first_word=(uint32_t)f.ram[256]|((uint32_t)f.ram[257]<<8)|
        ((uint32_t)f.ram[258]<<16)|((uint32_t)f.ram[259]<<24);
    assert((first_word&0xff)==8 && ((first_word>>8)&0xff)==224 &&
        ((first_word>>16)&0xff)==0);
    uint32_t source_data=(uint32_t)f.ram[272]|((uint32_t)f.ram[273]<<8)|
        ((uint32_t)f.ram[274]<<16)|((uint32_t)f.ram[275]<<24);
    assert(source_data==0x1234);
    assert(!amd_sdma_ih_bridge_trap(&b,0x5678)); /* unread entry is not replaced */
    assert(amd_ih_controller_ack(&c,c.transport.wptr)==AMD_IH_CONTROL_OK);
    assert(amd_sdma_ih_bridge_trap(&b,0x5678));
    assert(f.interrupts==2 && c.transport.wptr==64);
    struct amd_ih_controller masked=controller(&f);assert(amd_ih_controller_configure(&masked,false,true,true,true)==AMD_IH_CONTROL_OK);
    struct amd_sdma_ih_bridge mb={0};assert(amd_sdma_ih_bridge_init(&mb,&masked,&e));
    assert(!amd_sdma_ih_bridge_trap(&mb,1));
    struct amd_ih_controller bad=controller(&f);struct amd_sdma_ih_bridge bb={0};
    assert(amd_sdma_ih_bridge_init(&bb,&bad,&e));f.fail_write=true;
    assert(!amd_sdma_ih_bridge_trap(&bb,1) && bad.transport.stopped);
    puts("SDMA TRAP to IH controller bridge tests passed");return 0;
}
