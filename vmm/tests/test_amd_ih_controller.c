#include "amd_ih_controller.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct fixture { uint8_t ram[1024];unsigned writes,irqs;bool fail_dma,fail_irq; };
static bool write_dma(void *ctx,uint64_t a,const void *p,size_t n) {
    struct fixture *f=ctx;if(f->fail_dma || a>=1024 || n>1024-a)return false;
    f->writes++;memcpy(f->ram+a,p,n);return true;
}
static bool irq(void *ctx) {struct fixture *f=ctx;f->irqs++;return !f->fail_irq;}
static struct amd_ih_controller init(struct fixture *f) {
    memset(f,0,sizeof *f);struct amd_ih_transport t;struct amd_ih_controller c;
    assert(amd_ih_transport_init(&t,256,256,768,224,224,f,write_dma,irq));
    assert(amd_ih_controller_init(&c,&t));return c;
}
int main(void) {
    struct fixture f;struct amd_ih_controller c=init(&f);uint8_t event[32]={0};
    assert(amd_ih_controller_event(&c,event)==AMD_IH_CONTROL_MASKED_UNSUPPORTED && !f.writes);
    assert(amd_ih_controller_configure(&c,true,true,true,false)==AMD_IH_CONTROL_REARM_UNSUPPORTED);
    assert(!c.armed);
    for(unsigned mask=0;mask<7;mask++) {
        assert(amd_ih_controller_configure(&c,mask&1,mask&2,mask&4,true)==AMD_IH_CONTROL_OK);
        assert(amd_ih_controller_event(&c,event)==AMD_IH_CONTROL_MASKED_UNSUPPORTED && !f.writes && !f.irqs);
    }
    assert(amd_ih_controller_configure(&c,true,true,true,true)==AMD_IH_CONTROL_OK);
    for(unsigned n=0;n<16;n++) {
        event[0]=(uint8_t)n;unsigned old=c.transport.wptr;
        assert(amd_ih_controller_event(&c,event)==AMD_IH_CONTROL_OK);
        assert(c.pending && !c.armed && f.irqs==n+1 && f.writes==2*(n+1));
        assert(f.ram[256+old]==n && c.transport.wptr==((old+32)&255));
        struct amd_ih_controller before=c;
        assert(amd_ih_controller_event(&c,event)==AMD_IH_CONTROL_PENDING_UNSUPPORTED);
        assert(amd_ih_controller_configure(&c,true,true,false,true)==AMD_IH_CONTROL_PENDING_UNSUPPORTED);
        assert(amd_ih_controller_ack(&c,old)==AMD_IH_CONTROL_INVALID);
        assert(amd_ih_controller_ack(&c,1)==AMD_IH_CONTROL_INVALID);
        assert(!memcmp(&before,&c,sizeof c) && f.irqs==n+1);
        assert(amd_ih_controller_ack(&c,c.transport.wptr)==AMD_IH_CONTROL_OK);
        assert(!c.pending && c.armed && c.transport.rptr==c.transport.wptr && f.irqs==n+1);
        assert(amd_ih_controller_ack(&c,c.transport.wptr)==AMD_IH_CONTROL_INVALID);
    }
    assert(amd_ih_controller_configure(&c,false,false,false,false)==AMD_IH_CONTROL_OK);
    assert(!c.armed && amd_ih_controller_event(&c,event)==AMD_IH_CONTROL_MASKED_UNSUPPORTED);
    for(unsigned fail=0;fail<2;fail++) {
        c=init(&f);assert(amd_ih_controller_configure(&c,true,true,true,true)==AMD_IH_CONTROL_OK);
        f.fail_dma=!fail;f.fail_irq=fail;
        assert(amd_ih_controller_event(&c,event)==AMD_IH_CONTROL_IO_FAILED && c.transport.stopped && !c.armed);
        assert(amd_ih_controller_ack(&c,c.transport.wptr)==AMD_IH_CONTROL_INVALID);
        assert(amd_ih_controller_configure(&c,true,true,true,true)==AMD_IH_CONTROL_INVALID);
    }
    c=init(&f);struct amd_ih_controller before=c;struct amd_ih_transport bad=c.transport;bad.wptr=0;
    assert(!amd_ih_controller_init(&c,&bad) && !memcmp(&c,&before,sizeof c));
    bad=c.transport;bad.bytes=0;assert(!amd_ih_controller_init(&c,&bad));
    assert(amd_ih_controller_ack(NULL,0)==AMD_IH_CONTROL_INVALID);
    puts("IH serialized enable, full RPTR acknowledgement, rearm and wrap tests passed");return 0;
}
