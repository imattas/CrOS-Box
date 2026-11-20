#include "intel_spi_descriptor.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void put(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
int main(void){
    uint8_t flash[4096]={0};struct intel_spi_descriptor d={0},before;uint32_t v=99;
    assert(!intel_spi_descriptor_access(&d,0xb4,4,false,&v) && v==99);
    put(flash+0x10,0x0ff0a55a);put(flash+0x14,7);put(flash+0x18,0x12345678);put(flash+0x1c,0x87654321);
    put(flash+0x70,0x49300024);put(flash+0x74,0xabcde123);put(flash+0x78,0x76543210);
    assert(intel_spi_descriptor_load(&d,flash,sizeof flash));
    assert(intel_spi_descriptor_access(&d,0xb0,4,false,&v) && v==0);
    assert(intel_spi_descriptor_access(&d,0xb4,4,false,&v) && v==0x0ff0a55a);
    const uint32_t expected[]={0x0ff0a55a,7,0x12345678,0x87654321,0x49300024,0xabcde123,0x76543210};
    for(unsigned i=0;i<7;i++){
        v=i<4?i*4:0x1000+(i-4)*4;
        assert(intel_spi_descriptor_access(&d,0xb0,4,true,&v));
        uint32_t control=0;assert(intel_spi_descriptor_access(&d,0xb0,4,false,&control) && control==v);
        assert(intel_spi_descriptor_access(&d,0xb4,4,false,&v) && v==expected[i]);
    }
    /* Observability reads loaded descriptor state, not changing backing bytes. */
    put(flash+0x70,0x11223344);v=0x1000;
    assert(intel_spi_descriptor_access(&d,0xb0,4,true,&v));
    assert(intel_spi_descriptor_access(&d,0xb4,4,false,&v) && v==0x49300024);
    before=d;
    const uint32_t bad[]={1,0x10,0x100c,0x2000,0x3000,0x7000,0x8000,0x1ffc,0x80001000};
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++){
        v=bad[i];assert(!intel_spi_descriptor_access(&d,0xb0,4,true,&v));
        assert(!memcmp(&d,&before,sizeof d));
    }
    v=99;assert(!intel_spi_descriptor_access(&d,0xb4,4,true,&v));
    assert(!intel_spi_descriptor_access(&d,0xb0,2,false,&v) && v==99);
    assert(!intel_spi_descriptor_access(&d,0xb1,4,false,&v));
    assert(!intel_spi_descriptor_load(&d,flash,31));
    put(flash+0x14,0);assert(!intel_spi_descriptor_load(&d,flash,sizeof flash));
    put(flash+0x14,7);put(flash+0x10,0);assert(!intel_spi_descriptor_load(&d,flash,sizeof flash));
    assert(!memcmp(&d,&before,sizeof d));
    put(flash+0x10,0x0ff0a55a);assert(intel_spi_descriptor_load(&d,flash,sizeof flash));
    v=0x1000;assert(intel_spi_descriptor_access(&d,0xb0,4,true,&v));
    assert(intel_spi_descriptor_access(&d,0xb4,4,false,&v) && v==0x11223344);
    puts("SPI descriptor loading, selected data, snapshots and rejection passed");
}
