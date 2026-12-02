#include "amd_stoney_sdma.h"
#include "amd_stoney_sdma_ih_bridge.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct fixture { unsigned traps; };
static bool mem_read(void *ctx, uint64_t a, void *out, size_t n)
{ (void)ctx; (void)a; memset(out, 0, n); return true; }
static bool mem_write(void *ctx, uint64_t a, const void *in, size_t n)
{ (void)ctx; (void)a; (void)in; (void)n; return true; }
static bool trap(void *ctx, uint32_t value)
{ struct fixture *f = ctx; f->traps++; return value == 0x42; }
struct memory { uint8_t b[32768]; };
static bool mem_read_real(void *ctx,uint64_t a,void *out,size_t n)
{ struct memory *m=ctx; if(a>=sizeof m->b||n>sizeof m->b-a)return false;memcpy(out,m->b+a,n);return true; }
static bool mem_write_real(void *ctx,uint64_t a,const void *in,size_t n)
{ struct memory *m=ctx; if(a>=sizeof m->b||n>sizeof m->b-a)return false;memcpy(m->b+a,in,n);return true; }
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static bool ih_deliver(void *ctx){struct memory *m=ctx; m->b[0x3fff]++; return true;}

int main(void)
{
    struct fixture f = {0};
    struct amd_sdma base = {.context=&f, .read=mem_read, .write=mem_write,
                            .trap_context=&f, .trap=trap};
    struct amd_stoney_sdma s;
    uint32_t control;
    size_t done = 0;
    uint32_t packet[2] = {6, 0x42};
    assert(amd_stoney_sdma_init(&s, &base));
    assert(amd_stoney_sdma_control_read(&s, &control) && control == 0);
    assert(!amd_stoney_sdma_control_write(&s, 4));
    assert(amd_stoney_sdma_execute(&s, packet, sizeof packet, &done) == AMD_SDMA_UNSUPPORTED);
    assert(f.traps == 0 && done == 0);
    assert(amd_stoney_sdma_control_write(&s, 3));
    assert(amd_stoney_sdma_execute(&s, packet, sizeof packet, &done) == AMD_SDMA_OK);
    assert(f.traps == 1 && done == sizeof packet);
    assert(amd_stoney_sdma_control_write(&s, 2));
    done = 0;
    assert(amd_stoney_sdma_execute(&s, packet, sizeof packet, &done) == AMD_SDMA_UNSUPPORTED);
    assert(f.traps == 1 && done == 0);
    struct memory m={0}; const uint32_t copy[]={2,0x2000,0,0,0xdeadbeef};
    for(unsigned i=0;i<5;i++)put32(m.b+0x1000+4*i,copy[i]);
    struct amd_sdma ring_base={.context=&m,.read=mem_read_real,.write=mem_write_real};
    assert(amd_stoney_sdma_init(&s,&ring_base));
    assert(amd_stoney_sdma_register_write(&s,0x81*4,4,0x10));
    assert(amd_stoney_sdma_register_write(&s,0x80*4,4,1|(6<<1)|0x1000));
    assert(amd_stoney_sdma_register_write(&s,0x89*4,4,0x3000));
    assert(amd_stoney_sdma_register_write(&s,0x85*4,4,20<<2));
    assert(amd_stoney_sdma_service(&s)==AMD_SDMA_OK);
    assert(s.rb_rptr==(20<<2) && m.b[0x2000]==0xef && m.b[0x2003]==0xde);
    assert(m.b[0x3000]==20 && m.b[0x3001]==0 && m.b[0x3002]==0 && m.b[0x3003]==0);
    assert(amd_stoney_sdma_service(&s)==AMD_SDMA_OK);
    memset(&m,0,sizeof m); f.traps=0;
    put32(m.b+0x1000,6); put32(m.b+0x1004,0x42);
    struct amd_sdma trap_ring_base={.context=&m,.read=mem_read_real,
                                    .write=mem_write_real,
                                    .trap_context=&f,.trap=trap};
    assert(amd_stoney_sdma_init(&s,&trap_ring_base));
    assert(amd_stoney_sdma_control_write(&s,1));
    assert(amd_stoney_sdma_register_write(&s,0x81*4,4,0x10));
    assert(amd_stoney_sdma_register_write(&s,0x80*4,4,1|(6<<1)));
    assert(amd_stoney_sdma_register_write(&s,0x85*4,4,8<<2));
    assert(amd_stoney_sdma_service(&s)==AMD_SDMA_OK);
    assert(f.traps==1 && s.rb_rptr==(8<<2));
    memset(&m,0,sizeof m); f.traps=0;
    put32(m.b+0x1000,6); put32(m.b+0x1004,0x42);
    assert(amd_stoney_sdma_init(&s,&trap_ring_base));
    assert(amd_stoney_sdma_register_write(&s,0x81*4,4,0x10));
    assert(amd_stoney_sdma_register_write(&s,0x80*4,4,1|(6<<1)));
    assert(amd_stoney_sdma_register_write(&s,0x85*4,4,8<<2));
    assert(amd_stoney_sdma_service(&s)==AMD_SDMA_UNSUPPORTED);
    assert(f.traps==0 && !s.executor.stopped && s.rb_rptr==0);
    /* The complete Stoney ring path can attach the separately modeled cz_ih
     * route.  This checks real SDMA packet execution, IH DMA publication and
     * delivery without borrowing the SDMA-v4.1 metadata. */
    memset(&m,0,sizeof m); put32(m.b+0x1000,6); put32(m.b+0x1004,0x77);
    struct amd_ih_transport it={0}; struct amd_ih_controller ic={0};
    assert(amd_ih_transport_init(&it,0x4000,256,0x5000,0,0,&m,mem_write_real,ih_deliver));
    assert(amd_ih_controller_init(&ic,&it));
    assert(amd_ih_controller_configure(&ic,true,true,true,true)==AMD_IH_CONTROL_OK);
    struct amd_ih_event ie={0}; struct amd_stoney_sdma_ih_bridge bridge={0};
    assert(amd_stoney_sdma_ih_bridge_init(&bridge,&ic,&ie,0));
    struct amd_sdma ring_exec={.context=&m,.read=mem_read_real,.write=mem_write_real};
    assert(amd_stoney_sdma_init(&s,&ring_exec));
    assert(amd_stoney_sdma_attach_ih(&s,&bridge));
    assert(amd_stoney_sdma_control_write(&s,1));
    assert(amd_stoney_sdma_register_write(&s,0x81*4,4,0x10));
    assert(amd_stoney_sdma_register_write(&s,0x80*4,4,1|(6<<1)));
    assert(amd_stoney_sdma_register_write(&s,0x85*4,4,8<<2));
    assert(amd_stoney_sdma_service(&s)==AMD_SDMA_OK);
    assert(m.b[0x3fff]==1 && ic.pending);
    uint32_t ih0=(uint32_t)m.b[0x4000]|((uint32_t)m.b[0x4001]<<8)|
        ((uint32_t)m.b[0x4002]<<16)|((uint32_t)m.b[0x4003]<<24);
    assert((ih0&0xff)==0 && ((ih0>>8)&0xff)==0xe0);
    assert(amd_ih_controller_ack(&ic,ic.transport.wptr)==AMD_IH_CONTROL_OK);
    puts("Stoney SDMA-v3 TRAP_ENABLE gate and explicit packet semantics passed");
    return 0;
}
