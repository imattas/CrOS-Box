#include "legacy.h"
#include <string.h>
static int first(uint8_t bits) {for(int i=0;i<8;i++)if(bits&(1u<<i))return i;return -1;}
static int pending(struct pic *p) {
    int n=first(p->irr & ~p->mask),active=first(p->isr);
    return n>=0 && (active<0 || n<active)?n:-1;
}
static void cascade(struct legacy *d) {
    /* Level inputs remain pending until the device deasserts; ISR priority
     * still prevents delivery until EOI. Edge inputs retain their latch. */
    for(unsigned i=0;i<2;i++) {
        uint8_t mask=(uint8_t)(d->elcr>>(8*i));
        d->pic[i].irr=(d->pic[i].irr&~mask)|((d->levels>>(8*i))&mask);
    }
    if(pending(&d->pic[1])>=0)d->pic[0].irr|=4;
    else d->pic[0].irr&=~4;
}
void legacy_init(struct legacy *d) {
    memset(d,0,sizeof *d);d->pic[0].mask=d->pic[1].mask=0xff;
    d->pic[0].base=8;d->pic[1].base=0x70;
    for(unsigned i=0;i<3;i++){d->pit[i].reload=65536;d->pit[i].access=3;d->pit[i].mode=3;}
}
void legacy_irq(struct legacy *d,unsigned irq,bool level) {
    if(irq>=16)return;
    unsigned bit=1u<<irq;
    if(level && !(d->levels&bit))d->pic[irq/8].irr|=1u<<(irq%8);
    if(level)d->levels|=bit;else d->levels&=~bit;
    cascade(d);
}
int legacy_pending(struct legacy *d) {
    cascade(d);int n=pending(&d->pic[0]);if(n<0)return -1;
    if(n==2){int slave=pending(&d->pic[1]);return slave<0?-1:d->pic[1].base+slave;}
    return d->pic[0].base+n;
}
static void ack(struct pic *p,int n) {p->irr&=~(1u<<n);if(!p->auto_eoi)p->isr|=1u<<n;}
int legacy_ack(struct legacy *d) {
    int vector=legacy_pending(d);if(vector<0)return -1;
    int n=pending(&d->pic[0]);ack(&d->pic[0],n);
    if(n==2)ack(&d->pic[1],pending(&d->pic[1]));
    cascade(d);return vector;
}
bool legacy_port(uint16_t p) {return p==0x20||p==0x21||p==0xa0||p==0xa1||(p>=0x40&&p<=0x43)||p==0x61||p==0x4d0||p==0x4d1;}
static uint64_t ticks(struct pit_channel *c,uint64_t now) {
    uint64_t elapsed=now>=c->started?now-c->started:0;
    return elapsed/1000000000*1193182+(elapsed%1000000000)*1193182/1000000000;
}
static uint16_t count(struct pit_channel *c,uint64_t now) {
    uint64_t t=ticks(c,now);
    if(c->mode==2||c->mode==3)return (uint16_t)(c->reload-t%c->reload);
    return (uint16_t)(t>=c->reload?0:c->reload-t);
}
uint8_t legacy_read(struct legacy *d,uint16_t port,uint64_t now) {
    if(port==0x4d0||port==0x4d1)return (uint8_t)(d->elcr>>(8*(port-0x4d0)));
    if(port==0x20||port==0xa0){struct pic *p=&d->pic[port==0xa0];return p->read_isr?p->isr:p->irr;}
    if(port==0x21||port==0xa1)return d->pic[port==0xa1].mask;
    if(port>=0x40&&port<=0x42) {
        struct pit_channel *c=&d->pit[port-0x40];uint16_t v=c->latched?c->latch:count(c,now);
        uint8_t result=(uint8_t)((c->access==2 || (c->access==3 && c->read_phase))?v>>8:v);
        if(c->access==3)c->read_phase^=1;
        if(c->access!=3 || !c->read_phase)c->latched=false;
        return result;
    }
    if(port==0x61) {
        struct pit_channel *c=&d->pit[2];bool out=false;
        if(c->enabled){uint64_t t=ticks(c,now);out=(c->mode==2||c->mode==3)?(t%c->reload<c->reload/2):t>=c->reload;}
        return (d->port61&0x0f)|((now/15000&1)?0x10:0)|(out?0x20:0);
    }
    return 0;
}
void legacy_write(struct legacy *d,uint16_t port,uint8_t v,uint64_t now) {
    if(port==0x4d0||port==0x4d1) {
        unsigned shift=8*(port-0x4d0);
        /* The original x86 i8259 driver reserves IRQ 0,1,2,8,13. */
        v&=port==0x4d0?0xf8:0xde;
        d->elcr=(uint16_t)((d->elcr&~(0xffu<<shift))|((unsigned)v<<shift));
        cascade(d);return;
    }
    if(port==0x20||port==0xa0) {
        struct pic *p=&d->pic[port==0xa0];
        if(v&0x10){p->icw1=v;p->step=1;p->mask=0;p->irr=p->isr=0;p->auto_eoi=false;}
        else if(v&8){if(v&2)p->read_isr=(v&1)!=0;}
        else if(v&0x20){int n=(v&0x40)?v&7:first(p->isr);if(n>=0)p->isr&=~(1u<<n);}
        cascade(d);return;
    }
    if(port==0x21||port==0xa1) {
        struct pic *p=&d->pic[port==0xa1];
        if(p->step==1){p->base=v&0xf8;p->step=(p->icw1&2)?((p->icw1&1)?3:0):2;}
        else if(p->step==2)p->step=(p->icw1&1)?3:0;
        else if(p->step==3){p->auto_eoi=(v&2)!=0;p->step=0;}
        else p->mask=v;
        cascade(d);return;
    }
    if(port==0x43) {
        unsigned channel=v>>6;if(channel==3)return; /* Read-back not implemented yet. */
        struct pit_channel *c=&d->pit[channel];unsigned access=(v>>4)&3;
        if(!access){if(!c->latched){c->latch=count(c,now);c->latched=true;c->read_phase=0;}return;}
        c->access=access;c->mode=(v>>1)&7;if(c->mode>5)c->mode-=4;
        c->write_phase=c->read_phase=0;c->latched=false;c->enabled=false;return;
    }
    if(port>=0x40&&port<=0x42) {
        struct pit_channel *c=&d->pit[port-0x40];
        if(c->access==3 && !c->write_phase){c->latch=v;c->write_phase=1;return;}
        uint16_t reload=c->access==1?v:c->access==2?(uint16_t)v<<8:c->latch|((uint16_t)v<<8);
        c->reload=reload?reload:65536;c->write_phase=0;c->started=now;c->fired=false;
        c->enabled=port!=0x42 || (d->port61&1);return;
    }
    if(port==0x61) {
        if(!(d->port61&1)&&(v&1)){d->pit[2].started=now;d->pit[2].fired=false;}
        d->port61=v;d->pit[2].enabled=(v&1)!=0;
    }
}
void legacy_tick(struct legacy *d,uint64_t now) {
    struct pit_channel *c=&d->pit[0];if(!c->enabled)return;
    if(ticks(c,now)<c->reload)return;
    if(c->mode==2||c->mode==3) {
        uint64_t period=(uint64_t)c->reload*1000000000/1193182;
        if(period)c->started+=((now-c->started)/period)*period;
    } else {if(c->fired)return;c->fired=true;}
    legacy_irq(d,0,false);legacy_irq(d,0,true);
}
