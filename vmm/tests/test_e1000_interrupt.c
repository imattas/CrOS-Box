#include "e1000_interrupt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct sink { bool level; unsigned edges; };
static void line(void *ctx,bool v) {struct sink *s=ctx;s->level=v;s->edges++;}
int main(void) {
    struct sink s={0};struct e1000_interrupt d;uint32_t v=99;
    assert(e1000_interrupt_init(&d,0,line,&s));
    assert(e1000_interrupt_event(&d,1) && !s.level);
    assert(e1000_interrupt_set_delivery_enabled(&d,false) && !s.level);
    assert(e1000_interrupt_write(&d,0xd0,4,1) && !s.level);
    assert(e1000_interrupt_set_delivery_enabled(&d,true) && s.level);
    assert(e1000_interrupt_write(&d,0xd0,4,1) && s.level && s.edges==1);
    assert(e1000_interrupt_write(&d,0xd0,4,0) && s.level);
    assert(e1000_interrupt_write(&d,0xd8,4,0xffffffff) && !s.level);
    assert(d.causes==1); /* Masking must not discard work. */
    assert(e1000_interrupt_write(&d,0xd0,4,1) && s.level);
    assert(e1000_interrupt_read(&d,0xc0,4,&v) && v==1 && !s.level);
    assert(e1000_interrupt_read(&d,0xc0,4,&v) && v==0);
    assert(e1000_interrupt_write(&d,0xc8,4,5) && s.level);
    assert(e1000_interrupt_write(&d,0xc0,4,1) && !s.level && d.causes==4);
    assert(e1000_interrupt_write(&d,0xd0,4,4) && s.level);
    assert(e1000_interrupt_write(&d,0xd0,4,8));
    assert(e1000_interrupt_read(&d,0xd0,4,&v) && v==13 && s.level);
    unsigned edges=s.edges;
    assert(e1000_interrupt_event(&d,4) && s.edges==edges);
    struct e1000_interrupt before=d;
    for(unsigned width=0;width<9;width++)if(width!=4) {
        v=99;assert(!e1000_interrupt_read(&d,0xc0,width,&v) && v==99);
        assert(!e1000_interrupt_write(&d,0xc0,width,4));
    }
    assert(e1000_interrupt_write(&d,0xc4,4,1));
    assert(e1000_interrupt_read(&d,0xc4,4,&v) && v==1);
    before=d;
    assert(!e1000_interrupt_write(&d,0xd0,4,0x80000000));
    assert(!e1000_interrupt_event(&d,8)); /* 82540 RXSEQ is reserved. */
    assert(!e1000_interrupt_read(&d,0xc8,4,&v));
    assert(!e1000_interrupt_read(&d,0xd8,4,&v));
    assert(!e1000_interrupt_read(&d,0xc1,4,&v));
    assert(!e1000_interrupt_read(&d,0xc0,4,NULL));
    assert(!memcmp(&before,&d,sizeof d) && s.edges==edges);
    assert(e1000_interrupt_write(&d,0xc4,4,0));
    assert(e1000_interrupt_read(&d,0xc4,4,&v) && v==0);
    assert(e1000_interrupt_write(&d,0xc0,4,4) && !s.level);
    assert(e1000_interrupt_event(&d,1) && s.level);
    assert(e1000_interrupt_read(&d,0xc0,4,&v) && v==1 && !s.level);
    assert(!e1000_interrupt_init(&d,0x80000000,line,&s));
    assert(!e1000_interrupt_init(&d,0,NULL,&s));
    puts("E1000 cause retention, mask, acknowledgement, line transitions and rejection passed");
}
