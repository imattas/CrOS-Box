#include "intel_spi_rom.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void) {
    uint8_t bytes[256], out[128];
    for (unsigned i=0;i<sizeof bytes;i++) bytes[i]=(uint8_t)(i^0xa5);
    struct intel_spi_rom r,before;
    assert(intel_spi_rom_init(&r,bytes,sizeof bytes));
    assert(r.bios_control==0x20);
    uint32_t control=99;
    assert(intel_spi_rom_control(&r,1,false,&control) && control==0x20);
    before=r;control=0x28;
    assert(!intel_spi_rom_control(&r,2,true,&control));
    assert(!intel_spi_rom_control(&r,4,false,&control));
    assert(control==0x28 && !memcmp(&r,&before,sizeof r));
    assert(intel_spi_rom_read(&r,3,out,4) && !memcmp(out,bytes+3,4));
    assert(r.demand_fills==1 && r.prefetch_fills==0);
    assert(intel_spi_rom_read(&r,5,out,4) && r.cache_hits==1 && r.demand_fills==1);
    assert(intel_spi_rom_configure(&r,0x24));
    assert(!r.line[0].valid && !r.line[1].valid);
    assert(intel_spi_rom_read(&r,5,out,4) && r.uncached_reads==1);
    assert(intel_spi_rom_read(&r,5,out,4) && r.uncached_reads==2);
    assert(r.demand_fills==1);
    assert(intel_spi_rom_configure(&r,0x28));
    assert(intel_spi_rom_read(&r,0,out,4));
    assert(r.demand_fills==2 && r.prefetch_fills==1);
    assert(intel_spi_rom_read(&r,64,out,4) && !memcmp(out,bytes+64,4));
    assert(r.demand_fills==2 && r.prefetch_fills==2 && r.cache_hits==2);
    /* A crossing read consumes real line contents and prefetches safely. */
    assert(intel_spi_rom_read(&r,127,out,128) && !memcmp(out,bytes+127,128));
    assert(intel_spi_rom_read(&r,255,out,1) && out[0]==bytes[255]);
    before=r;memset(out,0x77,sizeof out);
    assert(!intel_spi_rom_read(&r,255,out,2));
    assert(!memcmp(&r,&before,sizeof r) && out[0]==0x77);
    assert(!intel_spi_rom_read(&r,SIZE_MAX,out,1));
    assert(!intel_spi_rom_read(&r,0,out,0));
    assert(!memcmp(&r,&before,sizeof r));
    /* Reserved mode and unimplemented protection/SMI changes must not commit. */
    const uint8_t rejected[]={0x2c,0x08,0x29,0x2a,0x68};
    for(unsigned i=0;i<sizeof rejected;i++) {
        assert(!intel_spi_rom_configure(&r,rejected[i]));
        assert(!memcmp(&r,&before,sizeof r));
    }
    assert(intel_spi_rom_configure(&r,0x38)); /* TSS is read-only zero. */
    assert(r.bios_control==0x28);
    assert(intel_spi_rom_configure(&r,0x20));
    uint64_t prefetched=r.prefetch_fills;
    assert(intel_spi_rom_read(&r,0,out,4));
    assert(r.prefetch_fills==prefetched);
    assert(intel_spi_rom_configure(&r,0x24));
    assert(intel_spi_rom_configure(&r,0x20));
    uint64_t demand=r.demand_fills;
    assert(intel_spi_rom_read(&r,0,out,4) && r.demand_fills==demand+1);
    for(unsigned i=0;i<sizeof bytes;i++) assert(bytes[i]==(uint8_t)(i^0xa5));
    puts("Intel SPI ROM modes, cache invalidation, boundaries and rejection passed");
}
