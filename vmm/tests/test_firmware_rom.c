#include "firmware_rom.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    uint8_t bytes[192],out[96];for(unsigned i=0;i<sizeof bytes;i++)bytes[i]=(uint8_t)i;
    struct firmware_rom r;assert(firmware_rom_init(&r,bytes,sizeof bytes));
    assert(firmware_rom_read(&r,FIRMWARE_ROM_HOST,3,out,4) && !memcmp(out,bytes+3,4));
    assert(firmware_rom_read(&r,FIRMWARE_ROM_HOST,4,out,4));
    assert(r.backing_reads[0]==2 && !r.buffer_hits[0] && !r.buffer[0].valid);
    assert(firmware_rom_configure(&r,1));
    assert(firmware_rom_read(&r,FIRMWARE_ROM_HOST,3,out,4) && r.backing_reads[0]==3 && r.buffer[0].valid);
    assert(firmware_rom_read(&r,FIRMWARE_ROM_HOST,4,out,4) && r.backing_reads[0]==3 && r.buffer_hits[0]==1);
    assert(firmware_rom_read(&r,FIRMWARE_ROM_USB,4,out,4) && r.backing_reads[1]==1 && !r.buffer[1].valid);
    assert(firmware_rom_configure(&r,3) && !r.buffer[0].valid);
    assert(firmware_rom_read(&r,FIRMWARE_ROM_USB,60,out,80) && !memcmp(out,bytes+60,80));
    assert(r.backing_reads[1]==4 && r.buffer[1].offset==128 && !r.buffer[0].valid);
    assert(firmware_rom_read(&r,FIRMWARE_ROM_USB,191,out,1) && out[0]==191 && r.buffer_hits[1]==1);
    struct firmware_rom before=r;memset(out,0x55,sizeof out);
    assert(!firmware_rom_read(&r,FIRMWARE_ROM_USB,191,out,2) && out[0]==0x55);
    assert(!firmware_rom_read(&r,FIRMWARE_ROM_HOST,SIZE_MAX,out,1));
    assert(!firmware_rom_read(&r,2,0,out,1));
    assert(!firmware_rom_read(&r,FIRMWARE_ROM_HOST,0,out,0));
    assert(!firmware_rom_read(&r,FIRMWARE_ROM_HOST,0,NULL,1));
    assert(!firmware_rom_configure(&r,4));
    assert(!memcmp(&r,&before,sizeof r));
    assert(firmware_rom_configure(&r,0) && !r.buffer[1].valid);
    assert(firmware_rom_read(&r,FIRMWARE_ROM_USB,128,out,64) && !memcmp(out,bytes+128,64));
    assert(r.backing_reads[1]==5 && r.buffer_hits[1]==1);
    for(unsigned i=0;i<sizeof bytes;i++)assert(bytes[i]==(uint8_t)i);
    puts("Independent ROM prefetch, bypass, boundaries, invalidation and immutable data passed");
}
