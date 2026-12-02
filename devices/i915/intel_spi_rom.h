#ifndef CROS_BOX_INTEL_SPI_ROM_H
#define CROS_BOX_INTEL_SPI_ROM_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* Intel 326776-003 13.1.33: BIOS_CNTL reset 20h; SRC bits3:2.
 * Immutable ROM only. 64-byte demand reads are documented. Two retained
 * lines and adjacent-line prefetch are functional software choices, not a
 * claim about physical cache capacity, replacement policy or SPI timing.
 * Protection, SMI, top swap and writable flash need separate backends. */
struct intel_spi_rom_line {bool valid;size_t offset;uint8_t bytes[64];};
struct intel_spi_rom {
    const uint8_t *bytes;size_t size;uint8_t bios_control;
    struct intel_spi_rom_line line[2];
    uint64_t demand_fills,prefetch_fills,cache_hits,uncached_reads;
};
static inline bool intel_spi_rom_init(struct intel_spi_rom *r,const uint8_t *bytes,size_t size) {
    if(!r || !bytes || !size || (size&63))return false;
    memset(r,0,sizeof *r);r->bytes=bytes;r->size=size;r->bios_control=0x20;return true;
}
static inline bool intel_spi_rom_configure(struct intel_spi_rom *r,uint8_t value) {
    /* Reject unsupported state changes, rather than report fake protection.
     * TSS (bit4) is read-only; no top-swap backend is exposed by this fixture. */
    if(!r || !r->bytes || (value&0xc0) || (value&0x23)!=0x20 || (value&0x0c)==0x0c)return false;
    r->bios_control=value&0x2f;
    if((value&0x0c)==4){r->line[0].valid=false;r->line[1].valid=false;}
    return true;
}
static inline bool intel_spi_rom_control(struct intel_spi_rom *r,unsigned width,bool write,uint32_t *value) {
    if(!r || !r->bytes || !value || width!=1)return false;
    if(write)return intel_spi_rom_configure(r,(uint8_t)*value);
    *value=r->bios_control;return true;
}
static inline bool intel_spi_rom_read(struct intel_spi_rom *r,size_t offset,void *out,size_t size) {
    if(!r || !r->bytes || !out || !size || offset>r->size || size>r->size-offset)return false;
    if((r->bios_control&0x0c)==4){
        memcpy(out,r->bytes+offset,size);r->uncached_reads++;return true;
    }
    uint8_t *p=out;
    while(size){
        size_t base=offset&~(size_t)63,inside=offset&63,count=64-inside;
        if(count>size)count=size;
        if(r->line[0].valid && r->line[0].offset==base)r->cache_hits++;
        else if(r->line[1].valid && r->line[1].offset==base){
            struct intel_spi_rom_line tmp=r->line[0];r->line[0]=r->line[1];r->line[1]=tmp;r->cache_hits++;
        }else{
            memcpy(r->line[0].bytes,r->bytes+base,64);
            r->line[0].offset=base;r->line[0].valid=true;r->demand_fills++;
        }
        memcpy(p,r->line[0].bytes+inside,count);
        if((r->bios_control&0x0c)==8 && r->size-base>64 &&
           (!r->line[1].valid || r->line[1].offset!=base+64)){
            memcpy(r->line[1].bytes,r->bytes+base+64,64);
            r->line[1].offset=base+64;r->line[1].valid=true;r->prefetch_fills++;
        }
        p+=count;offset+=count;size-=count;
    }
    return true;
}
#endif
