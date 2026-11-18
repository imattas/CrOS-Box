#include "firmware_platform.h"
#include "amd_pstate.h"
#include <string.h>

static bool mmio_read(void *context,uint32_t address,void *bytes,size_t size) {
    struct firmware_platform *p=context;
    if(amd_mmconf_contains(&p->mmconf,address))return amd_mmconf_read(&p->mmconf,address,bytes,size);
    return amd_pm_read(&p->pm,address,bytes,size);
}
static bool mmio_write(void *context,uint32_t address,const void *bytes,size_t size) {
    struct firmware_platform *p=context;
    if(amd_mmconf_contains(&p->mmconf,address))return amd_mmconf_write(&p->mmconf,address,bytes,size);
    return amd_pm_write(&p->pm,address,bytes,size);
}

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
    amd_mmconf_init(&p->mmconf);
    p->pm.context=p;p->pm.sleep_request=sleep_request;
    p->memory.mmio_context=p;p->memory.mmio_read=mmio_read;p->memory.mmio_write=mmio_write;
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
    if(p->paused || !value)return false;
    if(index==AMD_MMIO_CONF_BASE){*value=p->mmconf.value;return true;}
    if(amd_pstate_read(index,value))return true;
    /* S3_RESUME_EIP read semantics have not been established. */
    return firmware_memory_rdmsr(&p->memory,index,value);
}
bool firmware_platform_wrmsr(void *context,uint32_t index,uint64_t value) {
    struct firmware_platform *p=context;
    if(p->paused)return false;
    if(index==AMD_MMIO_CONF_BASE) {
        struct amd_mmconf candidate=p->mmconf;uint64_t base,size;
        if(!amd_mmconf_configure(&candidate,value))return false;
        /* Low-address diagnostic platform: disallow RAM aliases, windows above
         * 4 GiB, and overlap with the implemented FCH/PM1 block. This is a
         * supported-profile restriction, not a claimed silicon fault rule. */
        if(amd_mmconf_window(&candidate,&base,&size) &&
           (base<p->memory.size || base+size>UINT64_C(0x100000000) ||
            (base<UINT64_C(0xfed90000) && base+size>UINT64_C(0xfed80000))))return false;
        p->mmconf=candidate;return true;
    }
    /* Pinned coreboot e6103af7ae write_resume_eip.c: a single write captures
     * CPU state for restoration at the supplied entry on S3 wake. Repeated
     * writes reject; the interpreter still cannot deliver the hardware fault.
     * Capture precedes WRMSR's IP commit, but replaces the saved IP with entry. */
    if(index==0xc00110e0) {
        if(!firmware_resume_capture(&p->resume,&p->cpu,&p->memory,value))return false;
        p->saved_mmconf=p->mmconf.value;return true;
    }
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
    p->mmconf.value=p->saved_mmconf;
    /* sleep_type was checked above and restore cannot change PM1. */
    amd_pm_wake(&p->pm);p->paused=false;return true;
}
