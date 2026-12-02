#include "e1000_identity.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    const struct e1000_ids defaults={0x8086,0x100e,0x1111,0x2222};
    for(unsigned signature=0;signature<4;signature++)for(unsigned select=0;select<4;select++) {
        uint16_t words[64]={0};words[0]=0x3412;words[1]=0x7856;words[2]=0xab90;
        words[3]=0x0404;words[10]=(uint16_t)((signature<<14)|0x2000|select);words[15]=0x0080;
        words[11]=0x4567;words[12]=0x1234;words[13]=0x9876;words[14]=0x4321;
        words[0x24]=0x08c8;
        words[0x23]=0xa107;
        struct e1000_eecd e;assert(e1000_eecd_init(&e,words,64,true));
        struct e1000_identity out;memset(&out,0xa5,sizeof out);struct e1000_identity before=out;
        enum e1000_identity_result r=e1000_identity_scan(&e,&defaults,&out);
        assert(!e.hardware_busy && !e.request && !e.chip.selected);
        assert(!memcmp(words,e.chip.words,sizeof words));
        if(signature!=1) {assert(r==E1000_IDENTITY_NO_SIGNATURE && !memcmp(&out,&before,sizeof out));continue;}
        assert(r==E1000_IDENTITY_OK);
        assert(out.ids.vendor==((select&1)?0x4321:0x8086));
        assert(out.ids.device==((select&1)?0x9876:0x100e));
        assert(out.ids.subsystem==((select&2)?0x4567:0x2222));
        assert(out.ids.subvendor==((select&2)?0x1234:0x1111));
        const uint8_t mac[6]={0x12,0x34,0x56,0x78,0x90,0xab};
        assert(!memcmp(out.mac,mac,6));
        assert(out.init1==words[10] && out.init2==words[15] && out.compatibility==words[3]);
        assert(out.init3==0x08);
        assert(out.management==0xa107);
        assert(out.words_read==8+((select&1)?2:0)+((select&2)?2:0));
        /* A software-owned EEPROM cannot be stolen by startup work. */
        assert(e1000_eecd_write(&e,0x10,4,0x150));before=out;
        assert(e1000_identity_scan(&e,&defaults,&out)==E1000_IDENTITY_UNAVAILABLE);
        assert(!memcmp(&out,&before,sizeof out) && e.request);
    }
    assert(e1000_identity_scan(NULL,&defaults,NULL)==E1000_IDENTITY_INVALID);
    puts("EEPROM serial identity scan, signature gate, ID selectors and ownership tests passed");
}
