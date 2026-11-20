#include "intel_spi_clock.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    struct intel_spi_clock c={0};uint32_t v=0;uint64_t ns=99;
    assert(intel_spi_clock_access(&c,0x93,1,false,false,&v) && v==0xf8);
    assert(intel_spi_clock_hz(&c,false)==20000000);
    const uint8_t values[]={0xf8,0xf9,0xfc};
    const uint32_t rates[]={20000000,33000000,50000000};
    const uint64_t ticks[]={50,31,20};
    for(unsigned i=0;i<3;i++){
        v=values[i];assert(intel_spi_clock_access(&c,0x93,1,true,false,&v));
        assert(intel_spi_clock_hz(&c,false)==rates[i]);
        assert(intel_spi_clock_hz(&c,true)==20000000);
        assert(intel_spi_clock_duration(&c,false,1,&ns) && ns==ticks[i]);
        assert(intel_spi_clock_duration(&c,false,rates[i]/1000000,&ns) && ns==1000);
        assert(intel_spi_clock_duration(&c,true,20,&ns) && ns==1000);
        v=0;assert(intel_spi_clock_access(&c,0x93,1,false,false,&v) && v==values[i]);
    }
    const uint8_t bad[]={0,1,0x79,0xfa,0xfb,0xfd,0xfe,0xff};
    for(unsigned i=0;i<sizeof bad;i++){
        v=bad[i];assert(!intel_spi_clock_access(&c,0x93,1,true,false,&v) && c.selector==4);
    }
    v=0xf8;assert(intel_spi_clock_access(&c,0x93,1,true,true,&v) && c.selector==4);
    v=99;assert(!intel_spi_clock_access(&c,0x93,2,false,false,&v) && v==99);
    assert(!intel_spi_clock_access(&c,0x91,1,false,false,&v));
    assert(intel_spi_clock_duration(&c,false,0,&ns) && ns==0);
    ns=99;assert(!intel_spi_clock_duration(&c,false,UINT64_MAX,&ns) && ns==99);
    puts("SPI software clock reset, selection, fixed READ rate, locking and timing passed");
}
