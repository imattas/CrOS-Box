#include "microwire93.h"
#include <string.h>
/* Microchip DS21749G, READ and serial-interface timing. Command is start=1,
 * opcode=10, six address bits. The last address edge drives the dummy zero;
 * following rising clocks output MSB first and advance through all 64 words. */
bool microwire93_init(struct microwire93 *d,const uint16_t *words,size_t count) {
    if(!d || !words || count!=64)return false;
    struct microwire93 next={0};memcpy(next.words,words,sizeof next.words);
    *d=next;return true;
}
bool microwire93_pins(struct microwire93 *d,bool cs,bool clock,bool di) {
    if(!d || d->stopped)return false;
    bool rising=d->selected && cs && !d->clock && clock;
    d->selected=cs;d->clock=clock;
    if(!cs) {
        d->bits=0;d->command=0;d->address=0;d->position=0;
        d->reading=false;d->driven=false;d->output=false;return true;
    }
    if(!rising)return true;
    if(d->reading) {
        d->output=((d->words[d->address]>>(15-d->position))&1)!=0;
        if(++d->position==16) {d->position=0;d->address=(d->address+1)%64;}
        return true;
    }
    if(!d->bits && !di)return true;
    d->command=(uint16_t)((d->command<<1)|di);d->bits++;
    if(d->bits==3 && d->command!=6) {d->stopped=true;return false;}
    if(d->bits==9) {
        d->address=d->command&63;d->position=0;d->reading=true;
        d->driven=true;d->output=false;
    }
    return true;
}
