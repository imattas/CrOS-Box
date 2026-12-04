#include "firmware_platform.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
struct config_endpoint { unsigned calls;uint32_t value; };
static bool config_read(void *ctx,unsigned bus,unsigned dev,unsigned fn,unsigned off,unsigned size,uint32_t *value) {
    struct config_endpoint *e=ctx;
    if(bus!=17 || dev!=5 || fn!=3 || off!=0xabc || size!=4)return false;
    e->calls++;*value=e->value;return true;
}
static bool config_write(void *ctx,unsigned bus,unsigned dev,unsigned fn,unsigned off,unsigned size,uint32_t value) {
    struct config_endpoint *e=ctx;
    if(bus!=17 || dev!=5 || fn!=3 || off!=0xabc || size!=4)return false;
    e->calls++;e->value=value;return true;
}

int main(void) {
    uint8_t *ram=calloc(1,0x1000000);assert(ram);
    struct firmware_platform *p=calloc(1,sizeof *p);assert(p);
    assert(firmware_platform_init(p,ram,0x1000000,0));
    struct x86_fw_bus bus=firmware_platform_bus(p);
    /* PCI mechanism #1 shares the existing FCH LPC register model. */
    uint32_t pci_address=UINT32_C(0x8000a348),pci_value=0xdeadbeef;
    assert(bus.out(p,0xcf8,4,pci_address));
    assert(bus.in(p,0xcfc,4,&pci_value) && pci_value==0);
    pci_value=UINT32_C(0x00200000);
    assert(bus.out(p,0xcfc,4,pci_value) && p->lpc.decode==pci_value);
    pci_value=0;
    assert(bus.in(p,0xcfc,4,&pci_value) && pci_value==UINT32_C(0x00200000));
    pci_value=0xdeadbeef;
    assert(bus.out(p,0xcf8,4,UINT32_C(0x8000b348)));
    assert(!bus.in(p,0xcfc,4,&pci_value) && pci_value==0xdeadbeef);
    assert(bus.out(p,0xcf8,4,pci_address));
    pci_value=0;
    assert(bus.out(p,0xcfc,4,pci_value) && !p->lpc.decode);
    uint32_t features[4]={99,99,99,99};
    assert(bus.cpuid && bus.cpuid(p,0x80000008,0,features));
    assert(features[0]==0x3030 && features[1]==0 && features[2]==0 && features[3]==0);
    assert(!bus.cpuid(p,1,0,features) && features[0]==0x3030 && features[1]==0);
    assert(!bus.cpuid(p,0x80000008,0,NULL));
    assert(bus.cpuid(p,0x80000000,0,features) && features[0]==0x8000001f);
    uint64_t apic_bar=0;uint32_t apic_value=99;
    assert(bus.rdmsr(p,0x1b,&apic_bar) && apic_bar==0xfee00100);
    assert(!bus.read(p,0xfee00020,&apic_value,4) && apic_value==99);
    uint64_t timing=99;
    assert(bus.rdmsr(p,0xc0010061,&timing) && timing==0);
    assert(bus.rdmsr(p,0xc0010064,&timing) && timing==UINT64_C(0x8000000000000828));
    assert(!bus.wrmsr(p,0xc0010061,0) && !bus.wrmsr(p,0xc0010064,timing));
    p->cpu.cr0=0x11;p->cpu.ip=0x100;
    for(unsigned i=0;i<6;i++) {
        p->cpu.seg[i].base=0;p->cpu.seg[i].limit=UINT32_MAX;
        p->cpu.seg[i].db=true;p->cpu.seg[i].selector=i==X86_CS?8:16;
    }
    assert(bus.wrmsr(p,0x200,6));
    assert(bus.wrmsr(p,0x201,UINT64_C(0xffffff000800)));
    assert(bus.wrmsr(p,0x2ff,0x800));
    /* Real platform paths: indexed port and MMIO share the same PM register. */
    uint32_t pmvalue=99;uint8_t pmbyte=99;
    assert(bus.out(p,0xcd6,1,0xec) && bus.in(p,0xcd7,1,&pmvalue) && !pmvalue);
    assert(bus.out(p,0xcd7,1,1));
    assert(bus.read(p,0xfed803ec,&pmbyte,1) && pmbyte==1);
    pmbyte=0;assert(bus.write(p,0xfed803ec,&pmbyte,1));
    assert(bus.in(p,0xcd7,1,&pmvalue) && !pmvalue);
    assert(bus.wrmsr(p,0xc0010058,0xf8000019));
    uint32_t decode=0x200000;
    assert(bus.write(p,0xf80a3048,&decode,4) && p->lpc.decode==decode);
    decode=0;assert(bus.read(p,0xf80a3048,&decode,4) && decode==0x200000);
    decode=0;assert(bus.write(p,0xf80a3048,&decode,4) && !p->lpc.decode);
    assert(bus.wrmsr(p,0xc0010058,0));
    assert(bus.wrmsr(p,0x1b,0xfee00900));
    assert(bus.read(p,0xfee00020,&apic_value,4) && apic_value==0);
    assert(!bus.wrmsr(p,0x1b,0x900)); /* RAM overlap. */
    assert(!bus.wrmsr(p,0x1b,0xfed80900)); /* PM1 overlap. */
    assert(!bus.wrmsr(p,0x1b,UINT64_C(0x100000900))); /* Outside 32-bit platform. */
    assert(!bus.wrmsr(p,0xc0010058,0xfee00001)); /* ECAM cannot cover active APIC. */
    assert(bus.wrmsr(p,0x2ff,0x806));
    assert(!bus.read(p,0xfee00020,&apic_value,4)); /* UC required. */
    assert(bus.wrmsr(p,0x2ff,0x800));
    /* PM04 gates FCH aliases and PM1, but not independent APIC/ECAM. */
    assert(bus.out(p,0xcd6,1,4) && bus.out(p,0xcd7,1,0));
    uint16_t control=0x55aa, attempted=1;
    assert(!bus.read(p,0xfed80804,&control,2) && control==0x55aa);
    assert(!bus.write(p,0xfed80804,&attempted,2) && !p->pm.control);
    assert(!bus.read(p,0xfed803ec,&pmbyte,1));
    assert(bus.read(p,0xfee00020,&apic_value,4) && apic_value==0);
    assert(bus.wrmsr(p,0xc0010058,0xf8000019));
    assert(bus.read(p,0xf80a3048,&decode,4) && decode==0);
    assert(bus.wrmsr(p,0xc0010058,0));
    assert(bus.out(p,0xcd7,1,2));
    assert(bus.read(p,0xfed80804,&control,2) && control==0);
    assert(bus.out(p,0xcd6,1,0xec));
    struct config_endpoint endpoint={.value=0x12345678};
    p->mmconf.context=&endpoint;p->mmconf.read=config_read;p->mmconf.write=config_write;
    uint32_t config=0;uint64_t msr=99;
    assert(bus.rdmsr(p,0xc0010058,&msr) && msr==0);
    assert(!bus.read(p,0xf912babc,&config,4));
    assert(bus.wrmsr(p,0xc0010058,0xf8000019));
    assert(!bus.wrmsr(p,0x1b,0xf912b900)); /* Active ECAM cannot be shadowed. */
    assert(p->lapic.bar==0xfee00900);
    assert(bus.wrmsr(p,0x1b,0xfee00100));
    assert(bus.rdmsr(p,0xc0010058,&msr) && msr==0xf8000019);
    assert(bus.read(p,0xf912babc,&config,4) && config==0x12345678);
    config=0xdeadbeef;assert(bus.write(p,0xf912babc,&config,4) && endpoint.value==config);
    unsigned calls=endpoint.calls;
    assert(bus.wrmsr(p,0x2ff,0x806)); /* WB configuration accesses reject. */
    assert(!bus.read(p,0xf912babc,&config,4) && endpoint.calls==calls);
    assert(bus.wrmsr(p,0x2ff,0x800));
    assert(!bus.wrmsr(p,0xc0010058,1)); /* RAM collision. */
    assert(!bus.wrmsr(p,0xc0010058,0xfed00001)); /* PM1 collision. */
    assert(!bus.wrmsr(p,0xc0010058,UINT64_C(0x100000001))); /* Above this platform's address width. */
    assert(p->mmconf.value==0xf8000019);
    assert(bus.wrmsr(p,0xc0010058,0xf4000019));
    assert(!bus.read(p,0xf912babc,&config,4));
    assert(bus.read(p,0xf512babc,&config,4));
    assert(bus.wrmsr(p,0xc0010058,0xf4000018));
    assert(!bus.read(p,0xf512babc,&config,4));
    assert(bus.wrmsr(p,0xc0010058,0xf8000019));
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
    assert(bus.out(p,0xcd6,1,4) && bus.out(p,0xcd7,1,0));
    assert(firmware_platform_step(p,&bus)==X86_FW_UNSUPPORTED && !p->resume.captured);
    assert(bus.out(p,0xcd7,1,2) && bus.out(p,0xcd6,1,0xec));
    assert(bus.out(p,0xcd7,1,1));
    assert(firmware_platform_step(p,&bus)==X86_FW_UNSUPPORTED && !p->resume.captured);
    assert(bus.out(p,0xcd7,1,0));
    assert(bus.wrmsr(p,0x1b,0xfee00900));
    assert(firmware_platform_step(p,&bus)==X86_FW_UNSUPPORTED && !p->resume.captured);
    assert(bus.wrmsr(p,0x1b,0xfee00100));
    assert(firmware_platform_step(p,&bus)==X86_FW_OK);
    assert(p->cpu.ip==0x102 && p->resume.captured && p->resume.saved_cpu.ip==0x300);
    struct firmware_resume snapshot=p->resume;
    assert(bus.out(p,0xcd7,1,1));
    assert(!bus.write(p,0xfed80804,&sleep,2) && !p->paused);
    assert(bus.out(p,0xcd7,1,0) && bus.out(p,0xcd6,1,0xed));
    assert(bus.wrmsr(p,0x1b,0xfec00800));
    assert(!bus.write(p,0xfed80804,&sleep,2) && !p->paused); /* APIC suspend unimplemented. */
    assert(bus.wrmsr(p,0x1b,0xfec00000));
    assert(bus.wrmsr(p,0xc0010058,0xf4000019)); /* Captured mapping must be restored on wake. */
    p->cpu.ip=0x100;
    struct x86_fw_cpu before=p->cpu;
    assert(firmware_platform_step(p,&bus)==X86_FW_UNSUPPORTED);
    assert(!memcmp(&p->cpu,&before,sizeof before));
    assert(!memcmp(&p->resume,&snapshot,sizeof snapshot));
    uint64_t value=0x55;
    assert(!bus.rdmsr(p,0xc00110e0,&value) && value==0x55);
    assert(!bus.wrmsr(p,0xdeadbeef,0));
    uint8_t byte=0x77;assert(bus.write(p,0x900000,&byte,1));assert(!ram[0x900000]);
    assert(bus.load_fence(p) && !ram[0x900000]);
    assert(bus.store_fence(p) && !ram[0x900000]); /* SFENCE does not flush dirty WB data. */
    byte=0;assert(bus.read(p,0x900000,&byte,1) && byte==0x77);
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
    assert(!bus.load_fence(p));
    assert(!bus.store_fence(p));
    assert(!bus.cpuid(p,0x80000008,0,features) && features[0]==0x8000001f);
    assert(!bus.out(p,0xcd6,1,0xec) && !bus.in(p,0xcd7,1,&pmvalue));
    assert(!bus.wrmsr(p,0x2ff,0));
    assert(!bus.rdmsr(p,0x2ff,&value));
    assert(!bus.rdmsr(p,0xc0010064,&timing) && timing==UINT64_C(0x8000000000000828));
    /* A violated quiescence boundary must not partially wake PM1/the CPU. */
    p->memory.cache[0][0].valid=true;
    assert(!firmware_platform_wake(p));
    assert(p->paused && p->resume.suspended && p->pm.sleep_type==3);
    assert(p->pm.status==0 && p->pm.control==0xc00);
    assert(p->mmconf.value==0xf4000019);
    assert(p->lapic.bar==0xfec00000);
    assert(!memcmp(&p->cpu,&before,sizeof before));
    p->memory.cache[0][0].valid=false;
    /* Simulated loss of core state; preserved RAM is not rolled back. */
    memset(&p->cpu,0,sizeof p->cpu);memset(&p->memory.mtrr,0,sizeof p->memory.mtrr);
    p->memory.top_mem=0;ram[0x900000]=0x66;
    assert(firmware_platform_wake(p));saved.ip=0x300;
    assert(!memcmp(&p->cpu,&saved,sizeof saved));
    assert(!memcmp(&p->memory.mtrr,&snapshot.saved_mtrr,sizeof snapshot.saved_mtrr));
    assert(p->memory.top_mem==0x1000000 && ram[0x900000]==0x66);
    assert(p->mmconf.value==0xf8000019);
    assert(p->lapic.bar==0xfee00100);
    assert(bus.read(p,0xf912babc,&config,4) && config==0xdeadbeef);
    assert(!p->paused && p->pm.status==0x8000 && p->pm.control==0xc00 && !p->pm.sleep_type);
    assert(p->lpc.pm_index==0xec && bus.in(p,0xcd7,1,&pmvalue) && !pmvalue);
    assert(bus.rdmsr(p,0xc0010064,&timing) && timing==UINT64_C(0x8000000000000828));
    assert(firmware_platform_step(p,&bus)==X86_FW_OK && p->cpu.r[0]==0x12345678);
    assert(!bus.wrmsr(p,0xc00110e0,0x400));
    assert(!firmware_platform_wake(p));
    free(p);free(ram);puts("Firmware platform capture, PM1 suspend, park, wake and rejection tests passed");
}
