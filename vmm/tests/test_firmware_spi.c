#include "firmware_platform.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static void byte_write(struct firmware_platform *p,const struct x86_fw_bus *bus,uint32_t addr,uint8_t value) {
    assert(bus->write(p,addr,&value,1));
}
int main(void) {
    uint8_t *ram=calloc(1,0x1000000),*flash=calloc(1,SPI_NOR_SIZE);
    struct firmware_platform *p=malloc(sizeof *p);assert(ram && flash && p);
    const uint32_t config=0xf80a30a0,first=0xfec10000,second=0xfec20040;
    assert(firmware_platform_init(p,ram,0x1000000,0));
    struct x86_fw_bus bus=firmware_platform_bus(p);uint32_t value=99;
    assert(!firmware_platform_attach_flash(p,flash,SPI_NOR_SIZE-1));
    assert(firmware_platform_attach_flash(p,flash,SPI_NOR_SIZE));
    assert(!firmware_platform_attach_flash(p,flash,SPI_NOR_SIZE));
    /* Boundary validation alone: no access to the synthetic large RAM range. */
    p->memory.size=0xff800000;
    assert(!amd_fch_lpc_config_write(&p->lpc,0,0x14,3,0xa0,4,2));
    p->memory.size=0x1000000;
    assert(bus.wrmsr(p,0xc0010058,0xf8000019));
    assert(bus.read(p,0xf80a30b8,&value,4) && !value);
    byte_write(p,&bus,0xf80a30bb,1);
    assert(p->rom.enabled==1 && p->lpc.prefetch==0x1000000);
    assert(!bus.wrmsr(p,0xc00110e0,0x300) && !p->resume.captured);
    byte_write(p,&bus,0xf80a30bb,0);
    assert(bus.read(p,config,&value,4) && !value);
    assert(!bus.read(p,first,&value,4));
    value=first;assert(bus.write(p,config,&value,4));
    assert(bus.read(p,first+0x20,&value,2) && (value&0xffff)==1);
    assert(bus.out(p,0xcd6,1,4) && bus.out(p,0xcd7,1,0));
    assert(bus.read(p,first+0x20,&value,2) && (value&0xffff)==1);
    assert(bus.out(p,0xcd7,1,2));
    uint32_t invalid[]={0x1000,0xfed80300,0xf912b000,0xffffffc0,first|1,first|4,first|8,first|16};
    for(unsigned i=0;i<sizeof invalid/sizeof *invalid;i++) {
        assert(!bus.write(p,config,&invalid[i],4));
        assert(p->lpc.spi_bar==first);
    }
    assert(bus.wrmsr(p,0x1b,0xfee00900));value=0xfee00000;
    assert(!bus.write(p,config,&value,4) && p->lpc.spi_bar==first);
    assert(!bus.wrmsr(p,0x1b,first|0x900));
    assert(!bus.wrmsr(p,0xc0010058,0xfec00001)); /* 1MiB covers SPI, not FCH or APIC. */
    assert(bus.wrmsr(p,0x1b,0xfee00100));
    /* ROM enable gates the original bytes independently of SPI commands. */
    flash[0]=0xb8;flash[1]=0x12;flash[2]=0x34;flash[3]=0x56;flash[4]=0x78;
    value=99;assert(!bus.read(p,0xff000000,&value,4) && value==99);
    value=first|2;assert(bus.write(p,config,&value,4));
    value=99;assert(!bus.read(p,0xff000000,&value,4) && value==99); /* Range decode also required. */
    value=0x10;assert(bus.write(p,0xf80a3048,&value,4));
    assert(bus.read(p,0xff000000,&value,4) && value==0x563412b8);
    uint64_t reads=p->rom.backing_reads[0];
    byte_write(p,&bus,0xf80a30bb,1); /* Host prefetch, byte lane24. */
    assert(bus.read(p,0xff000000,&value,4) && value==0x563412b8);
    assert(bus.read(p,0xff000001,&value,4) && value==0x78563412);
    assert(p->rom.backing_reads[0]==reads+1 && p->rom.buffer_hits[0]==1);
    byte_write(p,&bus,0xf80a30ba,0x80); /* USB prefetch, byte lane23. */
    assert(bus.read(p,0xf80a30b8,&value,4) && value==0x1800000 && p->rom.enabled==3);
    assert(!p->rom.buffer[0].valid);
    struct firmware_rom saved_rom=p->rom;uint32_t bad_prefetch=0x9800000;
    assert(!bus.write(p,0xf80a30b8,&bad_prefetch,4));
    assert(!memcmp(&p->rom,&saved_rom,sizeof saved_rom) && p->lpc.prefetch==0x1800000);
    value=0;assert(bus.write(p,0xf80a30b8,&value,4) && !p->rom.enabled);
    uint16_t range=0xff01;assert(bus.write(p,0xf80a306c,&range,2));
    value=99;assert(!bus.read(p,0xff000000,&value,4) && value==99);
    range=0xff02;assert(bus.write(p,0xf80a306e,&range,2));
    assert(!bus.read(p,0xff030000,&value,4) && value==99);
    assert(!bus.read(p,0xff02ffff,&value,2) && value==99);
    assert(bus.read(p,0xff010000,&value,4) && !value);
    value=UINT32_C(0xffffff00);assert(bus.write(p,0xf80a306c,&value,4));
    assert(!bus.write(p,0xff000000,&value,4) && flash[0]==0xb8);
    assert(!bus.read(p,UINT32_MAX,&value,2));
    assert(!bus.wrmsr(p,0x1b,0xff100900));
    assert(!bus.wrmsr(p,0xc0010058,0xff000001));
    p->cpu.cr0=0x11;p->cpu.seg[X86_CS].db=true;p->cpu.seg[X86_CS].limit=UINT32_MAX;p->cpu.ip=0xff000000;
    assert(bus.wrmsr(p,0x200,0xff000005));
    assert(bus.wrmsr(p,0x201,UINT64_C(0x0000ffffff000800)));
    assert(bus.wrmsr(p,0x2ff,0x800));
    assert(firmware_platform_step(p,&bus)==X86_FW_OK && p->cpu.r[0]==0x78563412 && p->cpu.ip==0xff000005);
    assert(bus.wrmsr(p,0x200,0xff000006)); /* Unsupported WB ROM alias. */
    value=99;assert(!bus.read(p,0xff000000,&value,4) && value==99);
    assert(bus.wrmsr(p,0x200,0xff000005));
    value=first;assert(bus.write(p,config,&value,4));
    assert(!bus.read(p,0xff000000,&value,4));
    value=0;assert(bus.write(p,0xf80a3048,&value,4));
    assert(bus.wrmsr(p,0x1b,0xff100900));
    value=first|2;assert(!bus.write(p,config,&value,4)); /* ROM enable cannot shadow APIC. */
    assert(bus.wrmsr(p,0x1b,0xfee00100));
    assert(bus.wrmsr(p,0xc0010058,0xff000001));
    assert(!amd_fch_lpc_config_write(&p->lpc,0,0x14,3,0xa0,4,first|2));
    assert(bus.wrmsr(p,0xc0010058,0xf8000019));
    value=second;assert(bus.write(p,config,&value,4));
    assert(!bus.read(p,first+0x20,&value,2));
    assert(bus.read(p,second+0x20,&value,2) && (value&0xffff)==1);
    assert(!bus.read(p,second+255,&value,2));
    assert(!bus.write(p,second+255,&value,2));
    const uint8_t expected[]={0xde,0xad,0xbe,0xef};memcpy(flash+0x123456,expected,4);
    byte_write(p,&bus,second+0x45,3);byte_write(p,&bus,second+0x48,3);byte_write(p,&bus,second+0x4b,4);
    byte_write(p,&bus,second+0x80,0x12);byte_write(p,&bus,second+0x81,0x34);byte_write(p,&bus,second+0x82,0x56);
    byte_write(p,&bus,second+0x47,0x80);
    uint8_t received[4];assert(bus.read(p,second+0x83,received,4) && !memcmp(received,expected,4));
    assert(p->spi.commands==1 && !p->spi.errors && p->spi_touched);
    /* Write-enable then erase must produce an actual controller error on RO flash. */
    byte_write(p,&bus,second+0x45,6);byte_write(p,&bus,second+0x48,0);byte_write(p,&bus,second+0x4b,0);
    byte_write(p,&bus,second+0x47,0x80);
    byte_write(p,&bus,second+0x45,0x20);byte_write(p,&bus,second+0x48,3);
    byte_write(p,&bus,second+0x47,0x80);
    assert(p->spi.errors==1 && !memcmp(flash+0x123456,expected,4));
    assert(bus.read(p,second+2,&value,1) && (value&0x20));
    value=0;assert(bus.write(p,config,&value,4) && !p->lpc.spi_bar);
    assert(!bus.read(p,second,&value,1));
    assert(!bus.wrmsr(p,0xc00110e0,0x300)); /* SPI state not captured by S3. */
    free(p);free(flash);free(ram);
    puts("SPI relocation, ROM UC/WP fetch, collisions, real flash read, RO failure and S3 rejection passed");
}
