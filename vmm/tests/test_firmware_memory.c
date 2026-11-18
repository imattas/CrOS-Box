#include "firmware_memory.h"
#include "x86_firmware.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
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
    assert(!firmware_memory_wrmsr(&m,0xc001001d,0));
    assert(!firmware_memory_wrmsr(&m,0xfe,0x508));
    assert(!memcmp(&m,&before,sizeof m));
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
    free(ram);puts("Firmware memory MSR routing and atomic access tests passed");
}
