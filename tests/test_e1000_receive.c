#include "e1000_receive.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void frame(uint8_t *p,uint16_t type,uint16_t tci) {
    for(unsigned i=0;i<64;i++)p[i]=(uint8_t)(i+17);
    p[0]=2;p[12]=(uint8_t)(type>>8);p[13]=(uint8_t)type;
    p[14]=(uint8_t)(tci>>8);p[15]=(uint8_t)tci;p[16]=8;p[17]=0;
}
static void failure(struct e1000_filter *f,struct e1000_receive_control *c,
                    uint8_t *p,size_t n,size_t cap) {
    uint8_t before[64];memcpy(before,p,64);
    struct e1000_receive_prepared out,saved;
    memset(&out,0xa5,sizeof out);memcpy(&saved,&out,sizeof out);
    assert(!e1000_receive_prepare(f,c,p,n,cap,&out));
    assert(!memcmp(p,before,64) && !memcmp(&out,&saved,sizeof out));
}
int main(void) {
    struct e1000_filter f;e1000_filter_power_on(&f);
    struct e1000_receive_control c={.address={.unicast_promiscuous=true},
        .vlan_ethertype=0x8100};
    uint8_t p[64],before[64];struct e1000_receive_prepared out;
    /* Table 9-3: filter and stripping controls are independent. */
    for(unsigned tagged=0;tagged<2;tagged++)
    for(unsigned filter=0;filter<2;filter++)
    for(unsigned strip=0;strip<2;strip++)
    for(unsigned allow=0;allow<2;allow++) {
        c.vlan_filter=filter!=0;c.vlan_strip=strip!=0;
        assert(e1000_filter_write(&f,0x5600,4,allow?2:0));
        frame(p,tagged?0x8100:0x0800,0xa001);memcpy(before,p,64);
        bool accepted=!tagged || !filter || allow;
        bool stripped=accepted && tagged && strip;
        assert(e1000_receive_prepare(&f,&c,p,64,64,&out));
        assert(out.passes_filters==accepted && out.vlan_present==stripped);
        assert(out.length==(stripped?60u:64u));
        if(stripped) {
            assert(out.vlan_tci==0xa001 && !memcmp(p,before,12));
            assert(!memcmp(p+12,before+16,48));
        } else assert(!memcmp(p,before,64));
    }
    /* Full TCI field: priority/CFI must not contaminate the 12-bit VID. */
    c.vlan_filter=true;c.vlan_strip=true;
    for(unsigned tci=0;tci<65536;tci++) {
        unsigned vid=tci&4095;uint32_t addr=0x5600+4*(vid/32);
        assert(e1000_filter_write(&f,addr,4,1u<<(vid%32)));
        frame(p,0x8100,(uint16_t)tci);
        assert(e1000_receive_prepare(&f,&c,p,64,64,&out));
        assert(out.passes_filters && out.vlan_present && out.vlan_tci==tci);
        assert(e1000_filter_write(&f,addr,4,~(1u<<(vid%32))));
        frame(p,0x8100,(uint16_t)tci);memcpy(before,p,64);
        assert(e1000_receive_prepare(&f,&c,p,64,64,&out));
        assert(!out.passes_filters && !out.vlan_present && !memcmp(p,before,64));
    }
    /* CFI comparison is controlled by CFIEN, not VME or VFE. */
    assert(e1000_filter_write(&f,0x5600,4,2));
    for(unsigned bits=0;bits<32;bits++) {
        c.canonical_filter=(bits&1)!=0;c.canonical_value=(bits&2)!=0;
        c.vlan_filter=(bits&4)!=0;c.vlan_strip=(bits&8)!=0;
        frame(p,0x8100,(uint16_t)(1|((bits&16)?0x1000:0)));
        assert(e1000_receive_prepare(&f,&c,p,64,64,&out));
        assert(out.passes_filters==(!(bits&1) || ((bits&2)!=0)==((bits&16)!=0)));
    }
    c.canonical_filter=false;c.vlan_strip=true;c.vlan_filter=true;
    /* Configured EtherType, network byte order, no recursive tag stripping. */
    c.vlan_ethertype=0x88a8;frame(p,0x8100,1);memcpy(before,p,64);
    assert(e1000_receive_prepare(&f,&c,p,64,64,&out) && out.passes_filters);
    assert(!out.vlan_present && !memcmp(p,before,64));
    frame(p,0x88a8,1);p[16]=0x81;p[17]=0;
    assert(e1000_receive_prepare(&f,&c,p,64,64,&out) && out.vlan_present);
    assert(p[12]==0x81 && p[13]==0 && out.length==60);
    /* Address failure cannot be rescued by VLAN match or trigger stripping. */
    c.address.unicast_promiscuous=false;frame(p,0x88a8,1);memcpy(before,p,64);
    assert(e1000_receive_prepare(&f,&c,p,64,64,&out) && !out.passes_filters);
    assert(!memcmp(p,before,64));c.address.unicast_promiscuous=true;
    e1000_filter_reset(&f); /* VLAN table retained. */
    assert(e1000_receive_prepare(&f,&c,p,64,64,&out) && out.passes_filters);
    e1000_filter_power_on(&f);frame(p,0x88a8,1);failure(&f,&c,p,64,64);
    /* A known CFI rejection does not depend on unknown VFTA contents. */
    c.canonical_filter=true;c.canonical_value=true;memcpy(before,p,64);
    assert(e1000_receive_prepare(&f,&c,p,64,64,&out) && !out.passes_filters);
    assert(!memcmp(p,before,64));c.canonical_filter=false;
    c.vlan_filter=false;
    assert(e1000_receive_prepare(&f,&c,p,64,64,&out) && out.vlan_present);
    frame(p,0x88a8,1);
    for(size_t n=0;n<18;n++)failure(&f,&c,p,n,64);
    failure(&f,&c,p,65,64);
    memcpy(before,p,64);
    assert(e1000_receive_prepare(&f,&c,p,18,18,&out) && out.length==14);
    assert(!memcmp(p+18,before+18,46));
    frame(p,0x0800,1);
    assert(e1000_receive_prepare(&f,&c,p,14,14,&out) && out.length==14);
    c.address.multicast_mode=4;failure(&f,&c,p,64,64);c.address.multicast_mode=0;
    assert(!e1000_receive_prepare(NULL,&c,p,64,64,&out));
    assert(!e1000_receive_prepare(&f,NULL,p,64,64,&out));
    assert(!e1000_receive_prepare(&f,&c,NULL,64,64,&out));
    assert(!e1000_receive_prepare(&f,&c,p,64,64,NULL));
    puts("E1000 address/VLAN preparation: control matrix, 65536 TCI values, byte effects and failure atomicity passed");
}
