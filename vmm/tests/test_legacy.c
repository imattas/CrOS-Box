#include "legacy.h"
#include <assert.h>
#include <stdio.h>
static void setup(struct legacy *d) {
    legacy_init(d);
    legacy_write(d,0x20,0x11,0);legacy_write(d,0x21,0x20,0);
    legacy_write(d,0x21,4,0);legacy_write(d,0x21,1,0);
    legacy_write(d,0xa0,0x11,0);legacy_write(d,0xa1,0x28,0);
    legacy_write(d,0xa1,2,0);legacy_write(d,0xa1,1,0);
    legacy_write(d,0x21,0,0);legacy_write(d,0xa1,0,0);
}
int main(void) {
    struct legacy d;setup(&d);
    legacy_irq(&d,4,true);assert(legacy_pending(&d)==0x24);assert(legacy_ack(&d)==0x24);
    legacy_irq(&d,4,false);legacy_irq(&d,4,true);
    assert(legacy_pending(&d)==-1); /* In-service priority blocks same IRQ. */
    legacy_write(&d,0x20,0x20,0);assert(legacy_ack(&d)==0x24);
    legacy_write(&d,0x20,0x20,0);
    legacy_irq(&d,11,true);assert(legacy_ack(&d)==0x2b);
    legacy_write(&d,0xa0,0x20,0);legacy_write(&d,0x20,0x20,0);
    legacy_write(&d,0x21,0xff,0);legacy_irq(&d,0,true);assert(legacy_pending(&d)==-1);
    setup(&d);
    legacy_write(&d,0x43,0x34,0);legacy_write(&d,0x40,0xa9,0);legacy_write(&d,0x40,4,0); /* 1193 ticks */
    legacy_tick(&d,900000);assert(legacy_pending(&d)==-1);
    legacy_tick(&d,1100000);assert(legacy_ack(&d)==0x20);
    legacy_write(&d,0x20,0x20,1100000);legacy_tick(&d,2100000);assert(legacy_ack(&d)==0x20);
    legacy_write(&d,0x43,0xb0,0);legacy_write(&d,0x42,0xa9,0);legacy_write(&d,0x42,4,0);
    legacy_write(&d,0x61,1,0);
    assert(!(legacy_read(&d,0x61,900000)&0x20));assert(legacy_read(&d,0x61,1100000)&0x20);
    setup(&d);assert(legacy_port(0x4d0)&&legacy_port(0x4d1));
    legacy_write(&d,0x4d0,0xff,0);legacy_write(&d,0x4d1,0xff,0);
    assert(legacy_read(&d,0x4d0,0)==0xf8);assert(legacy_read(&d,0x4d1,0)==0xde);
    legacy_irq(&d,7,true);assert(legacy_ack(&d)==0x27);
    assert(legacy_pending(&d)==-1);
    legacy_write(&d,0x20,0x20,0);assert(legacy_ack(&d)==0x27);
    legacy_irq(&d,7,false);legacy_write(&d,0x20,0x20,0);assert(legacy_pending(&d)==-1);
    legacy_irq(&d,10,true);assert(legacy_ack(&d)==0x2a);
    legacy_write(&d,0xa0,0x20,0);legacy_write(&d,0x20,0x20,0);
    assert(legacy_ack(&d)==0x2a);legacy_irq(&d,10,false);
    legacy_write(&d,0xa0,0x20,0);legacy_write(&d,0x20,0x20,0);assert(legacy_pending(&d)==-1);
    legacy_write(&d,0x21,0x80,0);legacy_irq(&d,7,true);assert(legacy_pending(&d)==-1);
    legacy_write(&d,0x21,0,0);assert(legacy_pending(&d)==0x27);
    puts("8259 cascade, priority, masking and PIT timing tests passed");
}
