#include "e1000_identity.h"
static bool pins(struct e1000_eecd *e,bool cs,bool clock,bool di) {
    return e1000_eecd_hardware_pins(e,cs,clock,di);
}
static bool read_word(struct e1000_eecd *e,unsigned address,uint16_t *out) {
    if(!pins(e,false,false,false) || !pins(e,true,false,false))return false;
    unsigned command=0x180u|address;
    for(int bit=8;bit>=0;bit--) {
        bool di=((command>>bit)&1)!=0;
        if(!pins(e,true,false,di) || !pins(e,true,true,di))return false;
    }
    uint16_t word=0;
    for(unsigned bit=0;bit<16;bit++) {
        if(!pins(e,true,false,false) || !pins(e,true,true,false))return false;
        uint32_t v;
        if(!e1000_eecd_read(e,0x10,4,&v))return false;
        word=(uint16_t)((word<<1)|((v>>3)&1));
    }
    if(!pins(e,false,false,false))return false;
    *out=word;return true;
}
static bool read_counted(struct e1000_eecd *e,unsigned a,uint16_t *v,unsigned *n) {
    if(!read_word(e,a,v))return false;
    (*n)++;return true;
}
enum e1000_identity_result e1000_identity_scan(struct e1000_eecd *e,
    const struct e1000_ids *defaults,struct e1000_identity *out) {
    if(!e || !defaults || !out)return E1000_IDENTITY_INVALID;
    if(!e1000_eecd_hardware_begin(e))return E1000_IDENTITY_UNAVAILABLE;
    struct e1000_identity next={.ids=*defaults};
    enum e1000_identity_result result=E1000_IDENTITY_IO;
    if(!read_counted(e,10,&next.init1,&next.words_read))goto finish;
    if((next.init1&0xc000)!=0x4000) {result=E1000_IDENTITY_NO_SIGNATURE;goto finish;}
    /* Intel 317453 rev4 table 5-5. Its bit-0 selector governs vendor/device;
     * subsections 5.6.10/11 mistakenly repeat subsystem wording. */
    if(!read_counted(e,15,&next.init2,&next.words_read) ||
       !read_counted(e,3,&next.compatibility,&next.words_read))goto finish;
    for(unsigned i=0;i<3;i++) {
        uint16_t word;if(!read_counted(e,i,&word,&next.words_read))goto finish;
        next.mac[2*i]=(uint8_t)word;next.mac[2*i+1]=(uint8_t)(word>>8);
    }
    if((next.init1&2) &&
       (!read_counted(e,11,&next.ids.subsystem,&next.words_read) ||
        !read_counted(e,12,&next.ids.subvendor,&next.words_read)))goto finish;
    if((next.init1&1) &&
       (!read_counted(e,13,&next.ids.device,&next.words_read) ||
        !read_counted(e,14,&next.ids.vendor,&next.words_read)))goto finish;
    uint16_t control3;
    if(!read_counted(e,0x24,&control3,&next.words_read))goto finish;
    next.init3=(uint8_t)(control3>>8);
    if(!read_counted(e,0x23,&next.management,&next.words_read))goto finish;
    result=E1000_IDENTITY_OK;
finish:
    /* A failed underlying device remains stopped; never hide that by reset. */
    if(!pins(e,false,false,false) || !e1000_eecd_hardware_end(e))return E1000_IDENTITY_IO;
    if(result==E1000_IDENTITY_OK)*out=next;
    return result;
}
