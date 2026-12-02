#include "e1000_filter.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    struct e1000_filter f; e1000_filter_power_on(&f);
    uint32_t v=99;bool match=true;
    const uint8_t dst[6]={2,3,4,5,6,7},src[6]={8,9,10,11,12,13};
    assert(!e1000_filter_read(&f,0x5400,4,&v) && v==99);
    assert(e1000_filter_exact(&f,dst,src,&match) && !match);
    for(unsigned i=0;i<16;i++) {
        assert(e1000_filter_write(&f,0x5400+8*i,4,0x05040302));
        assert(e1000_filter_write(&f,0x5404+8*i,4,0x80000706));
        assert(e1000_filter_exact(&f,dst,src,&match) && match);
        for(unsigned byte=0;byte<6;byte++) {
            uint8_t other[6];memcpy(other,dst,6);other[byte]^=0x80;
            assert(e1000_filter_exact(&f,other,src,&match) && !match);
        }
        assert(e1000_filter_write(&f,0x5404+8*i,4,0x0706));
    }
    assert(e1000_filter_exact(&f,dst,src,&match) && !match);
    assert(e1000_filter_write(&f,0x5478,4,0x0b0a0908));
    assert(e1000_filter_write(&f,0x547c,4,0x80010d0c));
    assert(e1000_filter_exact(&f,dst,src,&match) && match);
    assert(e1000_filter_exact(&f,dst,dst,&match) && !match);
    for(unsigned bank=0;bank<2;bank++)for(unsigned i=0;i<128;i++) {
        unsigned a=(bank?0x5600:0x5200)+4*i;
        v=99;assert(!e1000_filter_read(&f,a,4,&v) && v==99);
        assert(e1000_filter_write(&f,a,4,0x12340000+bank*128+i));
    }
    struct e1000_filter before=f;
    for(unsigned n=0;n<9;n++)if(n!=4) {
        assert(!e1000_filter_write(&f,0x5400,n,0));
        v=99;assert(!e1000_filter_read(&f,0x5400,n,&v) && v==99);
    }
    assert(!e1000_filter_write(&f,0x5404,4,0x80020000));
    assert(!e1000_filter_write(&f,0x5404,4,0x00040000));
    assert(!e1000_filter_write(&f,0x5401,4,0));
    assert(!e1000_filter_write(&f,0x5480,4,0));
    assert(!e1000_filter_write(&f,0x5800,4,0));
    assert(!memcmp(&f,&before,sizeof f));
    e1000_filter_reset(&f);
    assert(e1000_filter_exact(&f,dst,src,&match) && !match);
    assert(e1000_filter_read(&f,0x547c,4,&v) && v==0x00010d0c);
    assert(e1000_filter_read(&f,0x5478,4,&v) && v==0x0b0a0908);
    for(unsigned bank=0;bank<2;bank++)for(unsigned i=0;i<128;i++) {
        assert(e1000_filter_read(&f,(bank?0x5600:0x5200)+4*i,4,&v));
        assert(v==0x12340000+bank*128+i);
    }
    e1000_filter_power_on(&f);
    assert(!e1000_filter_read(&f,0x5200,4,&v));
    assert(e1000_filter_write(&f,0x5404,4,0x80000706));
    match=true;assert(!e1000_filter_exact(&f,dst,src,&match) && match);
    e1000_filter_reset(&f);
    assert(e1000_filter_exact(&f,dst,src,&match) && !match);
    assert(!e1000_filter_read(&f,0x5400,4,&v));
    /* Published 01:AA:00:12:34:56 example, modes 0..3. */
    const uint8_t multicast[6]={1,0xaa,0,0x12,0x34,0x56};
    const unsigned index[4]={0x563,0xac6,0x58d,0x634};
    for(unsigned mode=0;mode<4;mode++) {
        e1000_filter_power_on(&f);
        match=true;
        assert(!e1000_filter_multicast_lookup(&f,multicast,mode,&match) && match);
        assert(e1000_filter_write(&f,0x5200+4*(index[mode]/32),4,1u<<(index[mode]%32)));
        assert(e1000_filter_multicast_lookup(&f,multicast,mode,&match) && match);
        assert(e1000_filter_write(&f,0x5200+4*(index[mode]/32),4,~(1u<<(index[mode]%32))));
        assert(e1000_filter_multicast_lookup(&f,multicast,mode,&match) && !match);
    }
    e1000_filter_power_on(&f);
    for(unsigned id=0;id<4096;id++) {
        uint32_t a=0x5600+4*(id/32),bit=1u<<(id%32);
        assert(e1000_filter_write(&f,a,4,bit));
        assert(e1000_filter_vlan_lookup(&f,id,&match) && match);
        assert(e1000_filter_vlan_lookup(&f,id^1,&match) && !match);
        e1000_filter_reset(&f);
        assert(e1000_filter_vlan_lookup(&f,id,&match) && match);
    }
    before=f;match=true;
    assert(!e1000_filter_vlan_lookup(&f,4096,&match) && match);
    assert(!e1000_filter_vlan_lookup(&f,0xffff,&match) && match);
    assert(!e1000_filter_multicast_lookup(&f,multicast,4,&match) && match);
    assert(!e1000_filter_multicast_lookup(&f,NULL,0,&match));
    assert(!e1000_filter_vlan_lookup(&f,0,NULL));
    assert(!memcmp(&f,&before,sizeof f));
    e1000_filter_power_on(&f);match=true;
    assert(!e1000_filter_vlan_lookup(&f,0,&match) && match);
    puts("E1000 receive-filter programming, exact match, retained reset and unknown-state tests passed");
}
