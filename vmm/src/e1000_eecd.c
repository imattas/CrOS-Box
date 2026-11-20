#include "e1000_eecd.h"
/* Intel 317453 rev4, 5.3.1 and 13.4.3; the attached pin device supplies DO.
 * Changes outside the supported functional envelope return explicit failure. */
static bool live(const struct e1000_eecd *d) {return d && d->initialized && !d->chip.stopped;}
static bool grant(const struct e1000_eecd *d) {return d->request && !d->hardware_busy;}
bool e1000_eecd_init(struct e1000_eecd *d,const uint16_t *words,size_t n,bool pull) {
    if(!d)return false;
    struct e1000_eecd next={0};
    if(!microwire93_init(&next.chip,words,n))return false;
    next.initialized=true;next.pull_high=pull;*d=next;return true;
}
bool e1000_eecd_read(struct e1000_eecd *d,uint32_t a,unsigned n,uint32_t *v) {
    if(!live(d) || a!=0x10 || n!=4 || !v)return false;
    bool output=d->chip.driven?d->chip.output:d->pull_high;
    *v=0x110u|d->pins|(output?8u:0)|(d->request?64u:0)|(grant(d)?128u:0);
    return true;
}
bool e1000_eecd_write(struct e1000_eecd *d,uint32_t a,unsigned n,uint32_t v) {
    if(!live(d) || a!=0x10 || n!=4 || (v&~0x3ffu) || (v&0x30)!=0x10)return false;
    bool request=(v&64)!=0;uint8_t pins=(uint8_t)(v&7);
    bool access=request && !d->hardware_busy;
    if(!access && pins!=d->pins)return false;
    if(grant(d) && !request && d->chip.selected)return false;
    if(access && !microwire93_pins(&d->chip,pins&2,pins&1,pins&4))return false;
    d->request=request;d->pins=pins;return true;
}
bool e1000_eecd_hardware_begin(struct e1000_eecd *d) {
    if(!live(d) || d->hardware_busy || grant(d) || d->chip.selected)return false;
    d->hardware_busy=true;return true;
}
bool e1000_eecd_hardware_pins(struct e1000_eecd *d,bool cs,bool clock,bool di) {
    if(!live(d) || !d->hardware_busy)return false;
    if(!microwire93_pins(&d->chip,cs,clock,di))return false;
    d->pins=(uint8_t)((cs?2:0)|(clock?1:0)|(di?4:0));return true;
}
bool e1000_eecd_hardware_end(struct e1000_eecd *d) {
    if(!live(d) || !d->hardware_busy || d->chip.selected)return false;
    d->hardware_busy=false;return true;
}
