#include "e1000_eecd.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    uint16_t words[64]={0};struct e1000_eecd d;uint32_t v;
    assert(e1000_eecd_init(&d,words,64,true));
    assert(e1000_eecd_read(&d,0x10,4,&v) && v==0x118);
    assert(e1000_eecd_hardware_begin(&d));
    assert(e1000_eecd_write(&d,0x10,4,0x150));
    assert(e1000_eecd_read(&d,0x10,4,&v) && !(v&128) && (v&64));
    struct e1000_eecd before=d;
    assert(!e1000_eecd_write(&d,0x10,4,0x152));
    assert(!memcmp(&d,&before,sizeof d));
    assert(e1000_eecd_hardware_end(&d));
    assert(e1000_eecd_read(&d,0x10,4,&v) && (v&128));
    assert(!e1000_eecd_hardware_begin(&d));
    assert(e1000_eecd_write(&d,0x10,4,0x152));
    before=d;assert(!e1000_eecd_write(&d,0x10,4,0x112));
    assert(!memcmp(&before,&d,sizeof d));
    assert(e1000_eecd_write(&d,0x10,4,0x150));
    assert(e1000_eecd_write(&d,0x10,4,0x110));
    assert(e1000_eecd_read(&d,0x10,4,&v) && !(v&192));
    before=d;
    assert(!e1000_eecd_write(&d,0x10,4,0x120)); /* No flash enable implementation. */
    assert(!e1000_eecd_write(&d,0x10,4,0x410));
    assert(!e1000_eecd_write(&d,0x10,2,0x110));
    v=99;assert(!e1000_eecd_read(&d,0x14,4,&v) && v==99);
    assert(!e1000_eecd_read(&d,0x10,4,NULL));
    assert(!memcmp(&before,&d,sizeof d));
    /* Read-only grant/presence/size/DO cannot be forged with software writes. */
    assert(e1000_eecd_write(&d,0x10,4,0x398));
    assert(e1000_eecd_read(&d,0x10,4,&v) && v==0x118);
    assert(e1000_eecd_hardware_begin(&d));
    assert(e1000_eecd_hardware_pins(&d,true,false,false));
    assert(!e1000_eecd_hardware_end(&d));
    assert(e1000_eecd_hardware_pins(&d,false,false,false));
    assert(e1000_eecd_hardware_end(&d));
    puts("EECD ownership, deferred grant, pin gating and rejected access tests passed");
}
