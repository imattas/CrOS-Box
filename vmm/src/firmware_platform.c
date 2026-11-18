#include "firmware_platform.h"
#include <string.h>

static bool sleep_request(void *context,unsigned type) {
    struct firmware_platform *p=context;
    if(type!=3 || p->paused || !firmware_resume_suspend(&p->resume))return false;
    p->paused=true;return true;
}
bool firmware_platform_init(struct firmware_platform *p,uint8_t *ram,size_t size,uint32_t base) {
    if(!p || !ram || !size || size>UINT32_MAX || (size&0x7fffff))return false;
    memset(p,0,sizeof *p);
    if(!firmware_memory_init(&p->memory,ram,size))return false;
    x86_fw_reset(&p->cpu,base);p->memory.cr0=&p->cpu.cr0;
    amd_pm_cold_reset(&p->pm);firmware_resume_init(&p->resume);
    p->pm.context=p;p->pm.sleep_request=sleep_request;
    p->memory.mmio_context=&p->pm;p->memory.mmio_read=amd_pm_read;p->memory.mmio_write=amd_pm_write;
    return true;
}
static bool read_memory(void *context,uint32_t address,void *bytes,size_t size) {
    struct firmware_platform *p=context;
    return !p->paused && firmware_memory_read(&p->memory,address,bytes,size);
}
static bool write_memory(void *context,uint32_t address,const void *bytes,size_t size) {
    struct firmware_platform *p=context;
    return !p->paused && firmware_memory_write(&p->memory,address,bytes,size);
}
static bool cache(void *context,bool writeback) {
    struct firmware_platform *p=context;
    return !p->paused && firmware_memory_cache(&p->memory,writeback);
}
bool firmware_platform_rdmsr(void *context,uint32_t index,uint64_t *value) {
    struct firmware_platform *p=context;
    /* S3_RESUME_EIP read semantics have not been established. */
    return !p->paused && firmware_memory_rdmsr(&p->memory,index,value);
}
bool firmware_platform_wrmsr(void *context,uint32_t index,uint64_t value) {
    struct firmware_platform *p=context;
    if(p->paused)return false;
    /* Pinned coreboot e6103af7ae write_resume_eip.c: a single write captures
     * CPU state for restoration at the supplied entry on S3 wake. Repeated
     * writes reject; the interpreter still cannot deliver the hardware fault.
     * Capture precedes WRMSR's IP commit, but replaces the saved IP with entry. */
    if(index==0xc00110e0)return firmware_resume_capture(&p->resume,&p->cpu,&p->memory,value);
    return firmware_memory_wrmsr(&p->memory,index,value);
}
struct x86_fw_bus firmware_platform_bus(struct firmware_platform *p) {
    return (struct x86_fw_bus){.context=p,.read=read_memory,.write=write_memory,
        .rdmsr=firmware_platform_rdmsr,.wrmsr=firmware_platform_wrmsr,.cache=cache};
}
enum x86_fw_result firmware_platform_step(struct firmware_platform *p,const struct x86_fw_bus *bus) {
    if(!bus || bus->context!=p)return X86_FW_INVALID;
    if(p->paused)return X86_FW_UNSUPPORTED;
    return x86_fw_step(&p->cpu,bus);
}
bool firmware_platform_wake(struct firmware_platform *p) {
    if(!p->paused || p->pm.sleep_type!=3 || !p->resume.suspended)return false;
    if(!firmware_resume_restore(&p->resume))return false;
    /* sleep_type was checked above and restore cannot change PM1. */
    amd_pm_wake(&p->pm);p->paused=false;return true;
}
