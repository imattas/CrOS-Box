#include "amd_ih_transport.h"
#include "amd_sdma.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct fixture { uint8_t ram[1024];unsigned writes,interrupts,fail_write;bool fail_irq; };
static bool write_dma(void *ctx,uint64_t a,const void *p,size_t n) {
    struct fixture *f=ctx;f->writes++;
    if(f->writes==f->fail_write || a>=sizeof f->ram || n>sizeof f->ram-a)return false;
    memcpy(f->ram+a,p,n);return true;
}
static bool deliver(void *ctx) {
    struct fixture *f=ctx;
    /* Delivery must observe both publication writes. */
    assert(f->writes>=2);f->interrupts++;return !f->fail_irq;
}
static struct amd_ih_transport init(struct fixture *f,uint32_t rp,uint32_t wp) {
    memset(f,0,sizeof *f);struct amd_ih_transport t;
    assert(amd_ih_transport_init(&t,256,256,768,rp,wp,f,write_dma,deliver));return t;
}
static bool read_dma(void *ctx,uint64_t a,void *p,size_t n) {
    struct fixture *f=ctx;if(a>=sizeof f->ram || n>sizeof f->ram-a)return false;
    memcpy(p,f->ram+a,n);return true;
}
struct event_source { struct amd_ih_transport *transport;uint8_t event[32];bool authorized; };
static bool trap(void *ctx,uint32_t context) {
    struct event_source *s=ctx;
    /* This fixture only establishes delivery of an explicitly supplied event.
     * No hard-coded timestamp/PASID is used as a physical GPU default. */
    if(context)return false;
    return amd_ih_transport_publish(s->transport,s->event,s->authorized)==AMD_IH_OK;
}
int main(void) {
    struct amd_ih_event routed={.timestamp=1234,.pasid=42,.source_data={0,7,8,9}};
    assert(amd_ih_sdma41_gfx_route(&routed,0x0fffffff));
    assert(routed.client_id==8 && routed.source_id==224 && routed.ring_id==0 &&
        routed.source_data[0]==0x0fffffff && routed.timestamp==1234 && routed.pasid==42 &&
        routed.source_data[1]==7 && routed.source_data[2]==8 && routed.source_data[3]==9);
    struct amd_ih_event saved=routed;
    assert(!amd_ih_sdma41_gfx_route(&routed,0x10000000) && !memcmp(&saved,&routed,sizeof saved));
    routed.vmid=1;saved=routed;
    assert(!amd_ih_sdma41_gfx_route(&routed,0) && !memcmp(&saved,&routed,sizeof saved));
    assert(!amd_ih_sdma41_gfx_route(NULL,0));
    struct fixture f;struct amd_ih_transport t=init(&f,0,0);
    const struct amd_ih_event metadata={.client_id=8,.source_id=224,.timestamp=1234,
        .source_data={0x11223344,0x55667788,0x99aabbcc,0xddeeff00}};
    uint8_t event[32];assert(amd_ih_event_encode(&metadata,event));
    assert(amd_ih_transport_publish(&t,event,false)==AMD_IH_NOT_AUTHORIZED);
    assert(!f.writes && !f.interrupts && !t.stopped);
    assert(amd_ih_transport_publish(&t,event,true)==AMD_IH_OK);
    assert(!memcmp(f.ram+256,event,32) && f.ram[768]==32 && t.wptr==32 && f.interrupts==1);
    assert(!amd_ih_transport_consume(&t,64) && !amd_ih_transport_consume(&t,1));
    assert(t.rptr==0 && amd_ih_transport_consume(&t,32));
    t=init(&f,224,224);
    assert(amd_ih_transport_publish(&t,event,true)==AMD_IH_OK && t.wptr==0);
    assert(!memcmp(f.ram+480,event,32) && f.ram[768]==0 && f.interrupts==1);
    assert(amd_ih_transport_consume(&t,0));
    t=init(&f,0,224);
    assert(amd_ih_transport_publish(&t,event,true)==AMD_IH_FULL && t.stopped);
    assert(!f.writes && !f.interrupts);
    assert(amd_ih_transport_publish(&t,event,true)==AMD_IH_STOPPED);
    for(unsigned fail=1;fail<=2;fail++) {
        t=init(&f,0,0);f.fail_write=fail;
        assert(amd_ih_transport_publish(&t,event,true)==AMD_IH_DMA && t.stopped);
        assert(!f.interrupts && t.wptr==0);
        assert(amd_ih_transport_publish(&t,event,true)==AMD_IH_STOPPED);
    }
    t=init(&f,0,0);f.fail_irq=true;
    assert(amd_ih_transport_publish(&t,event,true)==AMD_IH_DELIVERY && t.stopped);
    assert(t.wptr==32 && f.ram[768]==32 && f.interrupts==1);
    assert(!amd_ih_transport_consume(&t,32));
    struct amd_ih_transport before=t;
    assert(!amd_ih_transport_init(&t,257,256,768,0,0,&f,write_dma,deliver));
    assert(!amd_ih_transport_init(&t,256,255,768,0,0,&f,write_dma,deliver));
    assert(!amd_ih_transport_init(&t,256,256,256,0,0,&f,write_dma,deliver));
    assert(!amd_ih_transport_init(&t,256,256,769,0,0,&f,write_dma,deliver));
    assert(!amd_ih_transport_init(&t,256,256,768,256,0,&f,write_dma,deliver));
    assert(!amd_ih_transport_init(&t,UINT64_MAX-255,256,768,0,0,&f,write_dma,deliver));
    assert(!memcmp(&t,&before,sizeof t));
    t=init(&f,0,0);t.writeback=1024;
    assert(amd_ih_transport_publish(&t,event,true)==AMD_IH_DMA && !f.interrupts);
    /* Real root-stream TRAP publication followed by a fence. */
    const uint8_t stream[]={6,0,0,0,0,0,0,0,5,0,0,0,0x80,3,0,0,0,0,0,0,0x77,0,0,0};
    t=init(&f,0,0);struct event_source s={.transport=&t,.authorized=true};
    memcpy(s.event,event,32);
    struct amd_sdma d={.context=&f,.read=read_dma,.write=write_dma,.trap_context=&s,.trap=trap};
    size_t done=0;
    assert(amd_sdma_execute(&d,stream,sizeof stream,&done)==AMD_SDMA_OK && done==24);
    assert(f.interrupts==1 && f.ram[896]==0x77 && !memcmp(f.ram+256,event,32));
    t=init(&f,0,0);d.stopped=false;s.authorized=false;
    assert(amd_sdma_execute(&d,stream,sizeof stream,&done)==AMD_SDMA_INTERRUPT && done==0);
    assert(d.stopped && !f.writes && !f.interrupts && !f.ram[896]);
    assert(amd_sdma_execute(&d,stream+8,16,&done)==AMD_SDMA_STOPPED);
    d.stopped=false;d.trap=NULL;
    assert(amd_sdma_execute(&d,stream,sizeof stream,&done)==AMD_SDMA_UNSUPPORTED);
    for(size_t n=4;n<8;n++) {
        d.stopped=false;d.trap=trap;
        assert(amd_sdma_execute(&d,stream,n,&done)==AMD_SDMA_TRUNCATED && !f.writes);
    }
    uint8_t bad[24];memcpy(bad,stream,24);bad[7]=0x10;d.stopped=false;
    assert(amd_sdma_execute(&d,bad,24,&done)==AMD_SDMA_UNSUPPORTED && !f.writes);
    puts("IH ordered bus-DMA publication, wrap, bounds and delivery failure tests passed");return 0;
}
