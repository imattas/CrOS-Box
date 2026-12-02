#include "e1000_interrupt.h"
/* Intel 317453 revision 4.0, sections 13.4.17-21. 82540 RXSEQ is reserved;
 * unimplemented/ambiguous reserved fields reject rather than gaining state. */
#define CAUSES 0x0001f6d7u
#define MASKABLE (CAUSES|0x00000008u) /* RXSEQ may be masked; no event producer is modeled. */
static bool valid(const struct e1000_interrupt *d) {return d && d->line;}
static void update(struct e1000_interrupt *d) {
    bool level=!d->delivery_disabled && (d->causes&d->mask)!=0;
    if(level!=d->asserted) {d->asserted=level;d->line(d->context,level);}
}
bool e1000_interrupt_init(struct e1000_interrupt *d,uint32_t mask,
                           void (*line)(void *,bool),void *ctx) {
    if(!d || !line || (mask&~CAUSES))return false;
    *d=(struct e1000_interrupt){.mask=mask,.line=line,.context=ctx};return true;
}
bool e1000_interrupt_event(struct e1000_interrupt *d,uint32_t bits) {
    if(!valid(d) || (bits&~CAUSES))return false;
    d->causes|=bits;update(d);return true;
}
bool e1000_interrupt_set_delivery_enabled(struct e1000_interrupt *d,bool enabled) {
    if(!valid(d))return false;d->delivery_disabled=!enabled;update(d);return true;
}
bool e1000_interrupt_read(struct e1000_interrupt *d,uint32_t a,unsigned n,uint32_t *out) {
    if(!valid(d) || n!=4 || !out)return false;
    switch(a) {
    case 0xc0:*out=d->causes;d->causes=0;update(d);return true;
    case 0xd0:*out=d->mask;return true;
    case 0xc4:*out=d->throttle;return true;
    default:return false;
    }
}
bool e1000_interrupt_write(struct e1000_interrupt *d,uint32_t a,unsigned n,uint32_t v) {
    if(!valid(d) || n!=4)return false;
    /* IMC explicitly permits all-ones writes, including reserved fields. */
    if(a==0xd8) {d->mask&=~v;update(d);return true;}
    if(a==0xc4) {if(v&0xffff0000u)return false;d->throttle=v;return true;}
    if(v&~(a==0xd0?MASKABLE:CAUSES))return false;
    switch(a) {
    case 0xc0:d->causes&=~v;break;
    case 0xc8:d->causes|=v;break;
    case 0xd0:d->mask|=v;break;
    default:return false;
    }
    update(d);return true;
}
