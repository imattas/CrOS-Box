#include "firmware_memory.h"
#include "x86_firmware.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static unsigned device_calls;
static bool device_read(void *context,uint32_t address,void *bytes,size_t size) {
    assert(context==&device_calls);device_calls++;
    if(address!=0xfed80804 || size!=2)return false;
    ((uint8_t *)bytes)[0]=0x34;((uint8_t *)bytes)[1]=0x12;return true;
}
static bool device_write(void *context,uint32_t address,const void *bytes,size_t size) {
    assert(context==&device_calls);(void)address;(void)bytes;(void)size;
    device_calls++;return false;
}
int main(void) {
    size_t size=0x1000000;uint8_t *ram=calloc(1,size);assert(ram);
    struct firmware_memory m;
    assert(!firmware_memory_init(&m,ram,size-1));
    assert(firmware_memory_init(&m,ram,size));
    uint64_t value;uint8_t input[4]={1,2,3,4},output[4]={0};
    assert(firmware_memory_rdmsr(&m,0xc001001a,&value) && value==size);
    assert(firmware_memory_write(&m,0x100,input,4));
    assert(firmware_memory_read(&m,0x100,output,4) && !memcmp(input,output,4));
    assert(!firmware_memory_write(&m,(uint32_t)size-2,input,4) && ram[size-2]==0);
    assert(!firmware_memory_read(&m,UINT32_MAX,output,4));
    assert(firmware_memory_wrmsr(&m,0xc001001a,0x800000));
    memset(output,0xa5,4);
    assert(!firmware_memory_read(&m,0x7ffffe,output,4) && output[0]==0xa5);
    assert(!firmware_memory_write(&m,0x7ffffe,input,4) && ram[0x7ffffe]==0);
    assert(firmware_memory_write(&m,0x7ffffc,input,4));
    struct firmware_memory before=m;
    assert(!firmware_memory_wrmsr(&m,0xc001001a,0x800001));
    assert(!firmware_memory_wrmsr(&m,0xc001001a,UINT64_C(0x100000000)));
    assert(!firmware_memory_wrmsr(&m,0xc001001d,1));
    assert(!firmware_memory_wrmsr(&m,0xc001001d,UINT64_C(0x180000000)));
    assert(!firmware_memory_wrmsr(&m,0xfe,0x508));
    assert(!memcmp(&m,&before,sizeof m));
    assert(firmware_memory_rdmsr(&m,0xc001001d,&value) && value==0);
    assert(firmware_memory_wrmsr(&m,0xc001001d,UINT64_C(0x100000000)));
    assert(firmware_memory_wrmsr(&m,AMD_SYSCFG,0x7c0000));
    assert(!firmware_memory_read(&m,0xffffffff,output,1));
    assert(firmware_memory_wrmsr(&m,0xc001001d,0));
    assert(firmware_memory_wrmsr(&m,AMD_SYSCFG,AMD_VAR_ENABLE|AMD_FIXED_ENABLE|AMD_FIXED_MODIFY));
    assert(firmware_memory_wrmsr(&m,0x250,UINT64_C(0x1010101010101010)));
    assert(firmware_memory_wrmsr(&m,0x2ff,0xc00));
    assert(firmware_memory_read(&m,0x100,output,4));
    assert(!firmware_memory_write(&m,0x100,input,4));
    assert(firmware_memory_wrmsr(&m,0x250,UINT64_C(0x0808080808080808)));
    assert(firmware_memory_write(&m,0x100,input,4));
    assert(!firmware_memory_read(&m,0x100,output,4));
    /* One byte in DRAM, next byte in MMIO: reject the whole store. */
    assert(firmware_memory_wrmsr(&m,0x250,0x18));ram[0xffff]=0xa5;
    assert(!firmware_memory_write(&m,0xffff,input,2) && ram[0xffff]==0xa5);
    assert(firmware_memory_wrmsr(&m,0x2ff,0x800));
    assert(firmware_memory_write(&m,0xffff,input,2));
    assert(firmware_memory_wrmsr(&m,AMD_SYSCFG,0));
    assert(!firmware_memory_read(&m,0x100000,output,4));
    assert(!firmware_memory_write(&m,0x100000,input,4));
    assert(firmware_memory_init(&m,ram,size));
    struct x86_fw_cpu cpu;x86_fw_reset(&cpu,0);cpu.ip=0x100;cpu.r[1]=AMD_SYSCFG;
    ram[0x100]=0x0f;ram[0x101]=0x30;ram[0x102]=0x90;
    struct x86_fw_bus bus={.context=&m,.read=firmware_memory_read,.write=firmware_memory_write,
        .rdmsr=firmware_memory_rdmsr,.wrmsr=firmware_memory_wrmsr};
    assert(x86_fw_step(&cpu,&bus)==X86_FW_OK && cpu.ip==0x102);
    struct x86_fw_cpu saved=cpu;
    assert(x86_fw_step(&cpu,&bus)==X86_FW_MEMORY && !memcmp(&cpu,&saved,sizeof cpu));
    assert(firmware_memory_wrmsr(&m,AMD_SYSCFG,AMD_VAR_ENABLE));
    assert(x86_fw_step(&cpu,&bus)==X86_FW_OK && cpu.ip==0x103);
    ram[0x103]=0x0f;ram[0x104]=0x32;cpu.r[1]=0xc001001a;
    assert(x86_fw_step(&cpu,&bus)==X86_FW_OK && cpu.r[0]==size && cpu.r[2]==0);
    assert(firmware_memory_init(&m,ram,size));uint32_t cr0=0;m.cr0=&cr0;
    assert(firmware_memory_wrmsr(&m,0x2ff,0x806));
    ram[0x2000]=0x11;uint8_t byte=0x22;
    assert(firmware_memory_write(&m,0x2000,&byte,1) && ram[0x2000]==0x11);
    byte=0;assert(firmware_memory_read(&m,0x2000,&byte,1) && byte==0x22);
    assert(firmware_memory_cache(&m,true) && ram[0x2000]==0x22);
    ram[0x2000]=0x33;
    assert(firmware_memory_read(&m,0x2000,&byte,1) && byte==0x33);
    byte=0x44;assert(firmware_memory_write(&m,0x2000,&byte,1));
    assert(firmware_memory_cache(&m,false) && ram[0x2000]==0x33);
    assert(firmware_memory_read(&m,0x2000,&byte,1) && byte==0x33);
    byte=0x55;assert(firmware_memory_write(&m,0x2000,&byte,1));
    cr0=0x40000000;
    assert(firmware_memory_read(&m,0x2000,&byte,1) && byte==0x55 && ram[0x2000]==0x55);
    ram[0x2000]=0x66;
    assert(firmware_memory_read(&m,0x2000,&byte,1) && byte==0x66); /* No refill under CD. */
    cr0=0;assert(firmware_memory_cache(&m,false));
    for(unsigned n=0;n<9;n++){byte=(uint8_t)(n+1);assert(firmware_memory_write(&m,0x10000+n*0x1000,&byte,1));}
    assert(ram[0x10000]==1); /* Ninth same-set line evicts a dirty first way. */
    assert(firmware_memory_cache(&m,true));
    for(unsigned n=0;n<9;n++)assert(ram[0x10000+n*0x1000]==n+1);
    byte=0x77;assert(firmware_memory_write(&m,0x900000,&byte,1));
    assert(firmware_memory_wrmsr(&m,0xc001001a,0x800000));before=m;
    assert(!firmware_memory_cache(&m,true) && !memcmp(&m,&before,sizeof m));
    assert(firmware_memory_cache(&m,false)); /* Discard does not issue a write. */
    before=m;ram[0x7ffffe]=0xa5;
    assert(!firmware_memory_write(&m,0x7ffffe,input,4) && !memcmp(&m,&before,sizeof m) && ram[0x7ffffe]==0xa5);
    assert(firmware_memory_wrmsr(&m,0x2ff,0x801));byte=0xa5;
    assert(!firmware_memory_read(&m,0x1000,&byte,1) && byte==0xa5); /* WC not implemented yet. */
    assert(firmware_memory_init(&m,ram,size));x86_fw_reset(&cpu,0);cpu.ip=0x100;cpu.cr0=0x10;m.cr0=&cpu.cr0;
    assert(firmware_memory_wrmsr(&m,0x2ff,0x806));bus.cache=firmware_memory_cache;
    ram[0x100]=0x0f;ram[0x101]=0x09;ram[0x102]=0x0f;ram[0x103]=0x08;
    ram[0x2000]=0x10;byte=0x20;assert(firmware_memory_write(&m,0x2000,&byte,1));
    assert(ram[0x2000]==0x10);
    assert(x86_fw_step(&cpu,&bus)==X86_FW_OK && cpu.ip==0x102 && ram[0x2000]==0x20);
    byte=0x30;assert(firmware_memory_write(&m,0x2000,&byte,1));
    assert(x86_fw_step(&cpu,&bus)==X86_FW_OK && cpu.ip==0x104 && ram[0x2000]==0x20);
    assert(firmware_memory_init(&m,ram,size));
    m.mmio_context=&device_calls;m.mmio_read=device_read;m.mmio_write=device_write;
    assert(firmware_memory_read(&m,0xfed80804,output,2) && output[0]==0x34 && output[1]==0x12);
    assert(device_calls==1);
    memset(output,0xa5,4);
    assert(!firmware_memory_read(&m,UINT32_MAX,output,4) && output[0]==0xa5 && device_calls==1);
    assert(!firmware_memory_read(&m,(uint32_t)size-1,output,2) && device_calls==1);
    assert(!firmware_memory_write(&m,(uint32_t)size-1,input,2) && device_calls==1);
    assert(firmware_memory_read(&m,0x100,output,2) && device_calls==1);
    assert(!firmware_memory_write(&m,0xfed80804,input,2) && device_calls==2);
    cr0=0;m.cr0=&cr0;assert(firmware_memory_wrmsr(&m,0x2ff,0x806));
    assert(!firmware_memory_read(&m,0xfed80804,output,2) && device_calls==2); /* WB MMIO unsupported. */
    assert(firmware_memory_write(&m,0x900000,input,2));
    assert(firmware_memory_wrmsr(&m,0xc001001a,0x800000));
    assert(firmware_memory_wrmsr(&m,0x2ff,0x800));
    assert(!firmware_memory_read(&m,0x900000,output,2) && device_calls==2); /* Cached DRAM alias. */
    assert(firmware_memory_cache(&m,false));
    assert(!firmware_memory_read(&m,0x900000,output,2) && device_calls==3); /* Device rejects address. */
    assert(firmware_memory_wrmsr(&m,AMD_SYSCFG,AMD_VAR_ENABLE|AMD_FIXED_ENABLE|AMD_FIXED_MODIFY));
    assert(firmware_memory_wrmsr(&m,0x2ff,0xc00));
    assert(firmware_memory_wrmsr(&m,0x250,UINT64_C(0x1010101010101010)));
    assert(firmware_memory_read(&m,0x100,output,2) && device_calls==3);
    assert(!firmware_memory_write(&m,0x100,input,2) && device_calls==4);
    assert(firmware_memory_wrmsr(&m,0x250,UINT64_C(0x0808080808080808)));
    assert(firmware_memory_write(&m,0x100,input,2) && device_calls==4);
    assert(!firmware_memory_read(&m,0x100,output,2) && device_calls==5);
    m.mmio_read=NULL;memset(output,0xa5,4);
    assert(!firmware_memory_read(&m,0xfed80804,output,2) && device_calls==5 && output[0]==0xa5);
    free(ram);puts("Firmware memory routing, MMIO dispatch, writeback, discard and eviction tests passed");
}
