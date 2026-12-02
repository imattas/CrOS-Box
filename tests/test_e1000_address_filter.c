#include "e1000_filter.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const uint8_t unicast[14]={2,3,4,5,6,7,8,9,10,11,12,13,8,0};
static const uint8_t multicast[14]={1,0xaa,0,0x12,0x34,0x56,8,9,10,11,12,13,8,0};
static const uint8_t broadcast[14]={255,255,255,255,255,255,8,9,10,11,12,13,8,0};
static void expect(struct e1000_filter *f,struct e1000_address_control *c,
                   const uint8_t *h,bool wanted) {
    struct e1000_filter before=*f;bool result=!wanted;
    assert(e1000_filter_address(f,c,h,14,&result) && result==wanted);
    assert(!memcmp(f,&before,sizeof *f));
}
int main(void) {
    struct e1000_filter f; e1000_filter_power_on(&f);
    struct e1000_address_control c={0};
    /* Complete enable truth table with known empty address/hash tables. */
    for(unsigned i=0;i<128;i++)assert(e1000_filter_write(&f,0x5200+4*i,4,0));
    for(unsigned bits=0;bits<8;bits++) {
        c=(struct e1000_address_control){(bits&1)!=0,(bits&2)!=0,(bits&4)!=0,0};
        expect(&f,&c,unicast,(bits&1)!=0);
        expect(&f,&c,multicast,(bits&2)!=0);
        expect(&f,&c,broadcast,(bits&6)!=0);
    }
    e1000_filter_power_on(&f);c=(struct e1000_address_control){0};
    expect(&f,&c,unicast,false); /* Unknown MTA must not affect unicast. */
    c.unicast_promiscuous=true;expect(&f,&c,unicast,true);
    bool result=true;
    assert(!e1000_filter_address(&f,&c,multicast,14,&result) && result);
    c.multicast_promiscuous=true;expect(&f,&c,multicast,true);
    expect(&f,&c,broadcast,true);
    c=(struct e1000_address_control){.broadcast_accept=true};
    expect(&f,&c,broadcast,true);expect(&f,&c,unicast,false);
    assert(!e1000_filter_address(&f,&c,multicast,14,&result));
    c=(struct e1000_address_control){0};
    /* Exact DA match wins without consulting unknown MTA. */
    assert(e1000_filter_write(&f,0x5400,4,0x1200aa01));
    assert(e1000_filter_write(&f,0x5404,4,0x80005634));
    expect(&f,&c,multicast,true);
    e1000_filter_reset(&f);
    assert(!e1000_filter_address(&f,&c,multicast,14,&result));
    /* Source-address selection is not accidentally changed to DA-only. */
    assert(e1000_filter_write(&f,0x5478,4,0x0b0a0908));
    assert(e1000_filter_write(&f,0x547c,4,0x80010d0c));
    expect(&f,&c,unicast,true);expect(&f,&c,multicast,true);
    e1000_filter_reset(&f);expect(&f,&c,unicast,false);
    const unsigned hash[4]={0x563,0xac6,0x58d,0x634};
    for(unsigned mode=0;mode<4;mode++) {
        e1000_filter_power_on(&f);c.multicast_mode=mode;
        assert(e1000_filter_write(&f,0x5200+4*(hash[mode]/32),4,1u<<(hash[mode]%32)));
        expect(&f,&c,multicast,true);
        assert(e1000_filter_write(&f,0x5200+4*(hash[mode]/32),4,0));
        expect(&f,&c,multicast,false);
    }
    c.multicast_mode=0;
    /* BAM=0 still allows broadcast through perfect/imperfect filters. */
    assert(e1000_filter_write(&f,0x53fc,4,0x80000000));
    expect(&f,&c,broadcast,true);
    assert(e1000_filter_write(&f,0x53fc,4,0));
    expect(&f,&c,broadcast,false);
    assert(e1000_filter_write(&f,0x5400,4,0xffffffff));
    assert(e1000_filter_write(&f,0x5404,4,0x8000ffff));
    expect(&f,&c,broadcast,true);
    e1000_filter_reset(&f);expect(&f,&c,broadcast,false);
    /* Partial active RAR cannot yield a fabricated decision. */
    e1000_filter_power_on(&f);
    assert(e1000_filter_write(&f,0x5404,4,0x80000706));
    result=true;assert(!e1000_filter_address(&f,&c,unicast,14,&result) && result);
    c.unicast_promiscuous=true;expect(&f,&c,unicast,true);
    struct e1000_filter before=f;
    for(size_t n=0;n<14;n++) {
        result=true;assert(!e1000_filter_address(&f,&c,unicast,n,&result) && result);
    }
    c.multicast_mode=4;
    assert(!e1000_filter_address(&f,&c,unicast,14,&result) && result);
    c.multicast_mode=0;
    assert(!e1000_filter_address(NULL,&c,unicast,14,&result));
    assert(!e1000_filter_address(&f,NULL,unicast,14,&result));
    assert(!e1000_filter_address(&f,&c,NULL,14,&result));
    assert(!e1000_filter_address(&f,&c,unicast,14,NULL));
    assert(!memcmp(&before,&f,sizeof f));
    puts("E1000 address-stage selection, broadcast fallback, reset and bounds tests passed");
}
