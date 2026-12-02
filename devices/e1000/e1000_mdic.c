#include "e1000_mdic.h"
static bool valid(const struct e1000_mdic *m) {
    return m && m->interrupt && m->interrupt->line && m->transfer && !m->stopped;
}
bool e1000_mdic_init(struct e1000_mdic *m,struct e1000_interrupt *i,e1000_mdi_transfer fn,void *ctx) {
    if(!m || !i || !i->line || !fn)return false;
    *m=(struct e1000_mdic){.interrupt=i,.transfer=fn,.context=ctx};return true;
}
bool e1000_mdic_read(struct e1000_mdic *m,unsigned width,uint32_t *out) {
    if(!valid(m) || width!=4 || !out || !m->known)return false;
    *out=m->value;return true;
}
bool e1000_mdic_write(struct e1000_mdic *m,unsigned width,uint32_t value) {
    unsigned op=(value>>26)&3;
    /* Intel 317453 Table 13-14: software clears READY/ERROR on submission.
     * Busy overwrite and reserved opcodes have no supported contract. */
    if(!valid(m) || width!=4 || m->pending || (value&0xd0000000u) || (op!=1 && op!=2))return false;
    m->value=value;m->known=true;m->pending=true;return true;
}
bool e1000_mdic_service(struct e1000_mdic *m) {
    if(!valid(m))return false;
    if(!m->pending)return true;
    struct e1000_mdi_request r={.write=((m->value>>26)&3)==1,
        .phy=(uint8_t)((m->value>>21)&31),.reg=(uint8_t)((m->value>>16)&31),.data=(uint16_t)m->value};
    uint16_t sample=0;
    enum e1000_mdi_result result=m->transfer(m->context,&r,&sample);
    if(result==E1000_MDI_PENDING)return true;
    if(result!=E1000_MDI_DONE && (result!=E1000_MDI_READ_ERROR || r.write)) {
        m->stopped=true;return false;
    }
    if(!r.write)m->value=(m->value&0xffff0000u)|sample;
    if(result==E1000_MDI_READ_ERROR)m->value|=0x40000000u;
    m->value|=0x10000000u;m->pending=false;
    return !(m->value&0x20000000u) || e1000_interrupt_event(m->interrupt,0x200);
}
