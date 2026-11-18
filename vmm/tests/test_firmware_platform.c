#include "firmware_platform.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

int main(void) {
    uint8_t *ram=calloc(1,0x1000000);assert(ram);
    struct firmware_platform *p=calloc(1,sizeof *p);assert(p);
    assert(firmware_platform_init(p,ram,0x1000000,0));
    struct x86_fw_bus bus=firmware_platform_bus(p);
    p->cpu.cr0=0x11;p->cpu.ip=0x100;
    for(unsigned i=0;i<6;i++) {
        p->cpu.seg[i].base=0;p->cpu.seg[i].limit=UINT32_MAX;
        p->cpu.seg[i].db=true;p->cpu.seg[i].selector=i==X86_CS?8:16;
    }
    assert(bus.wrmsr(p,0x200,6));
    assert(bus.wrmsr(p,0x201,UINT64_C(0xffffff000800)));
    assert(bus.wrmsr(p,0x2ff,0x800));
    ram[0x100]=0x0f;ram[0x101]=0x30; /* WRMSR */
    const uint8_t store[]={0xa3,0x04,0x08,0xd8,0xfe};
    memcpy(ram+0x200,store,sizeof store); /* MOV [fed80804], EAX */
    const uint8_t resumed[]={0xb8,0x78,0x56,0x34,0x12};
    memcpy(ram+0x300,resumed,sizeof resumed);
    uint16_t sleep=0x2c00;
    assert(!bus.write(p,0xfed80804,&sleep,2)); /* No captured state yet. */
    assert(!p->paused && !p->pm.sleep_type && !p->pm.control);
    p->cpu.r[0]=0x300;p->cpu.r[1]=0xc00110e0;p->cpu.r[2]=0;
    p->cpu.r[4]=0x9000;p->cpu.fp[2].significand=UINT64_C(0x123456789abcdef0);
    struct x86_fw_cpu saved=p->cpu;
    assert(firmware_platform_step(p,&bus)==X86_FW_OK);
    assert(p->cpu.ip==0x102 && p->resume.captured && p->resume.saved_cpu.ip==0x300);
    struct firmware_resume snapshot=p->resume;
    p->cpu.ip=0x100;
    struct x86_fw_cpu before=p->cpu;
    assert(firmware_platform_step(p,&bus)==X86_FW_UNSUPPORTED);
    assert(!memcmp(&p->cpu,&before,sizeof before));
    assert(!memcmp(&p->resume,&snapshot,sizeof snapshot));
    uint64_t value=0x55;
    assert(!bus.rdmsr(p,0xc00110e0,&value) && value==0x55);
    assert(!bus.wrmsr(p,0xdeadbeef,0));
    uint8_t byte=0x77;assert(bus.write(p,0x900000,&byte,1));assert(!ram[0x900000]);
    /* Failed writeback must not park the CPU or accept PM1. */
    assert(bus.wrmsr(p,0xc001001a,0x800000));
    assert(!bus.write(p,0xfed80804,&sleep,2));
    assert(!p->paused && !p->resume.suspended && !p->pm.control && !ram[0x900000]);
    assert(bus.wrmsr(p,0xc001001a,0x1000000));
    for(unsigned type=1;type<=5;type++)if(type!=3) {
        uint16_t other=(uint16_t)(0x2000|(type<<10));
        assert(!bus.write(p,0xfed80804,&other,2));
    }
    assert(!firmware_platform_wake(p));
    p->cpu.ip=0x200;p->cpu.r[0]=sleep;
    assert(firmware_platform_step(p,&bus)==X86_FW_OK);
    assert(p->cpu.ip==0x205 && p->paused && p->resume.suspended);
    assert(p->pm.control==0xc00 && p->pm.sleep_type==3 && ram[0x900000]==0x77);
    before=p->cpu;
    assert(firmware_platform_step(p,&bus)==X86_FW_UNSUPPORTED && !memcmp(&p->cpu,&before,sizeof before));
    assert(!bus.write(p,0x900000,&byte,1));
    assert(!bus.read(p,0x900000,&byte,1));
    assert(!bus.wrmsr(p,0x2ff,0));
    assert(!bus.rdmsr(p,0x2ff,&value));
    /* A violated quiescence boundary must not partially wake PM1/the CPU. */
    p->memory.cache[0][0].valid=true;
    assert(!firmware_platform_wake(p));
    assert(p->paused && p->resume.suspended && p->pm.sleep_type==3);
    assert(p->pm.status==0 && p->pm.control==0xc00);
    assert(!memcmp(&p->cpu,&before,sizeof before));
    p->memory.cache[0][0].valid=false;
    /* Simulated loss of core state; preserved RAM is not rolled back. */
    memset(&p->cpu,0,sizeof p->cpu);memset(&p->memory.mtrr,0,sizeof p->memory.mtrr);
    p->memory.top_mem=0;ram[0x900000]=0x66;
    assert(firmware_platform_wake(p));saved.ip=0x300;
    assert(!memcmp(&p->cpu,&saved,sizeof saved));
    assert(!memcmp(&p->memory.mtrr,&snapshot.saved_mtrr,sizeof snapshot.saved_mtrr));
    assert(p->memory.top_mem==0x1000000 && ram[0x900000]==0x66);
    assert(!p->paused && p->pm.status==0x8000 && p->pm.control==0xc00 && !p->pm.sleep_type);
    assert(firmware_platform_step(p,&bus)==X86_FW_OK && p->cpu.r[0]==0x12345678);
    assert(!bus.wrmsr(p,0xc00110e0,0x400));
    assert(!firmware_platform_wake(p));
    free(p);free(ram);puts("Firmware platform capture, PM1 suspend, park, wake and rejection tests passed");
}
