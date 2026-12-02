#include "e1000_mdic.h"
#include <assert.h>
#include <stdio.h>
struct fixture {uint16_t words[32];unsigned calls;enum e1000_mdi_result result;bool irq;};
static void irq(void *p,bool level) {((struct fixture *)p)->irq=level;}
static enum e1000_mdi_result transfer(void *p,const struct e1000_mdi_request *r,uint16_t *out) {
    struct fixture *f=p;f->calls++;assert(r->phy==1);
    if(f->result==E1000_MDI_DONE) {
        if(r->write)f->words[r->reg]=r->data;else *out=f->words[r->reg];
    } else if(f->result==E1000_MDI_READ_ERROR)*out=0xa55a; /* Explicit sampled test data. */
    return f->result;
}
int main(void) {
    struct fixture f={.result=E1000_MDI_PENDING};f.words[31]=0x1234;
    struct e1000_interrupt i;assert(e1000_interrupt_init(&i,0,irq,&f));
    struct e1000_mdic m;assert(e1000_mdic_init(&m,&i,transfer,&f));
    uint32_t v=99;assert(!e1000_mdic_read(&m,4,&v) && v==99);
    assert(!e1000_mdic_write(&m,2,0x08200000));
    assert(!e1000_mdic_write(&m,4,0x00200000));
    assert(!e1000_mdic_write(&m,4,0x0c200000));
    assert(!e1000_mdic_write(&m,4,0x98200000));
    assert(e1000_mdic_write(&m,4,0x283f0000));
    assert(e1000_mdic_read(&m,4,&v) && v==0x283f0000 && f.calls==0);
    assert(!e1000_mdic_write(&m,4,0x08200000));
    assert(e1000_mdic_service(&m) && m.pending && !f.irq);
    assert(e1000_mdic_read(&m,4,&v) && !(v&0x10000000));
    f.result=E1000_MDI_DONE;
    assert(e1000_mdic_service(&m) && !m.pending && i.causes==0x200 && !f.irq);
    assert(e1000_mdic_read(&m,4,&v) && v==0x383f1234);
    assert(e1000_interrupt_write(&i,0xd0,4,0x200) && f.irq);
    assert(e1000_interrupt_read(&i,0xc0,4,&v) && v==0x200 && !f.irq);
    unsigned calls=f.calls;assert(e1000_mdic_service(&m) && f.calls==calls);
    assert(e1000_mdic_write(&m,4,0x0420beef));
    assert(f.words[0]==0);
    assert(e1000_mdic_service(&m) && f.words[0]==0xbeef && i.causes==0);
    assert(e1000_mdic_read(&m,4,&v) && v==0x1420beef);
    f.result=E1000_MDI_READ_ERROR;
    assert(e1000_mdic_write(&m,4,0x08210000));
    assert(e1000_mdic_service(&m));
    assert(e1000_mdic_read(&m,4,&v) && v==0x5821a55a);
    f.result=E1000_MDI_UNSUPPORTED;
    assert(e1000_mdic_write(&m,4,0x28220000));
    assert(!e1000_mdic_service(&m) && m.stopped && m.pending && !f.irq && i.causes==0);
    v=99;assert(!e1000_mdic_read(&m,4,&v) && v==99);
    assert(!e1000_mdic_write(&m,4,0x08200000));
    calls=f.calls;assert(!e1000_mdic_service(&m) && f.calls==calls);
    assert(e1000_mdic_init(&m,&i,transfer,&f));
    v=99;assert(!e1000_mdic_read(&m,4,&v) && v==99);
    f.result=E1000_MDI_READ_ERROR;
    assert(e1000_mdic_write(&m,4,0x2420abcd));
    assert(!e1000_mdic_service(&m) && m.stopped && f.words[0]==0xbeef);
    puts("MDIC pending, real backend effects, completion IRQ, sampled error and explicit stop passed");
}
