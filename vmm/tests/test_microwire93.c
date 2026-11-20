#include "microwire93.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void bit(struct microwire93 *d,bool v) {
    assert(microwire93_pins(d,true,false,v));
    assert(microwire93_pins(d,true,true,v));
    assert(microwire93_pins(d,true,false,v));
}
static void command(struct microwire93 *d,unsigned a) {
    assert(microwire93_pins(d,false,false,false));
    assert(microwire93_pins(d,true,false,false));
    bit(d,false); /* Leading zero is not a start bit. */
    unsigned packet=0x180|a;
    for(int i=8;i>=0;i--)bit(d,(packet>>i)&1);
    assert(d->driven && !d->output); /* Dummy zero after address. */
}
static unsigned read_word(struct microwire93 *d) {
    unsigned v=0;
    for(unsigned i=0;i<16;i++) {
        bit(d,false);assert(d->driven);v=(v<<1)|d->output;
    }
    return v;
}
int main(void) {
    uint16_t words[64];for(unsigned i=0;i<64;i++)words[i]=(uint16_t)(0xa501u+i*251u);
    struct microwire93 d;assert(microwire93_init(&d,words,64));
    assert(!d.driven);
    for(unsigned a=0;a<64;a++) {
        command(&d,a);assert(read_word(&d)==words[a]);
        assert(read_word(&d)==words[(a+1)%64]);
    }
    command(&d,63);for(unsigned i=0;i<130;i++)assert(read_word(&d)==words[(63+i)%64]);
    assert(microwire93_pins(&d,false,false,false) && !d.driven);
    /* Abort a partial command, then a partial data transfer. */
    assert(microwire93_pins(&d,true,false,false));bit(&d,true);bit(&d,true);
    command(&d,7);bit(&d,false);command(&d,8);assert(read_word(&d)==words[8]);
    /* No new output bit without a new rising clock edge. */
    assert(microwire93_pins(&d,true,true,false));struct microwire93 before=d;
    assert(microwire93_pins(&d,true,true,false));assert(!memcmp(&d,&before,sizeof d));
    assert(!microwire93_init(&d,words,63) && !memcmp(&d,&before,sizeof d));
    assert(!microwire93_init(&d,NULL,64));
    assert(microwire93_init(&d,words,64));
    assert(microwire93_pins(&d,true,false,false));bit(&d,true);bit(&d,false);
    assert(!microwire93_pins(&d,true,true,true) && d.stopped); /* WRITE 101 */
    assert(!microwire93_pins(&d,false,false,false));
    assert(!memcmp(words,d.words,sizeof words));
    puts("Microwire x16 READ, dummy bit, sequential wrap, abort and unsupported-write tests passed");
}
