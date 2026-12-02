#include "firmware_resume.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
int main(void) {
    uint8_t *ram=calloc(1,0x1000000);assert(ram);
    struct firmware_memory m;assert(firmware_memory_init(&m,ram,0x1000000));
    struct x86_fw_cpu cpu;x86_fw_reset(&cpu,0);cpu.cr0=0x11;
    cpu.seg[X86_CS].db=true;cpu.seg[X86_CS].limit=UINT32_MAX;cpu.seg[X86_CS].selector=8;
    cpu.r[4]=0x1000;cpu.fp[3].significand=UINT64_C(0x123456789abcdef0);
    cpu.gdt_base=0x500;cpu.gdt_limit=31;cpu.flags=2;m.cr0=&cpu.cr0;
    assert(firmware_memory_wrmsr(&m,0x2ff,0x806));
    struct firmware_resume s;firmware_resume_init(&s);
    assert(!firmware_resume_suspend(&s) && !firmware_resume_restore(&s));
    assert(!firmware_resume_capture(&s,&cpu,&m,UINT64_C(0x100000000)));
    assert(firmware_memory_wrmsr(&m,0x2ff,0x801)); /* WC fetch unsupported. */
    assert(!firmware_resume_capture(&s,&cpu,&m,0x300) && !s.captured);
    assert(firmware_memory_wrmsr(&m,0x2ff,0x806));
    assert(firmware_resume_capture(&s,&cpu,&m,0x300));
    struct firmware_resume before=s;struct x86_fw_cpu saved=cpu;
    struct amd_mtrr saved_mtrr=m.mtrr;
    assert(!firmware_resume_capture(&s,&cpu,&m,0x400) && !memcmp(&s,&before,sizeof s));
    assert(!firmware_resume_restore(&s) && !memcmp(&s,&before,sizeof s));
    uint8_t byte=0x77;assert(firmware_memory_write(&m,0x900000,&byte,1));
    assert(ram[0x900000]==0);
    assert(firmware_memory_wrmsr(&m,0xc001001a,0x800000));
    assert(!firmware_resume_suspend(&s) && !memcmp(&s,&before,sizeof s) && ram[0x900000]==0);
    assert(firmware_memory_wrmsr(&m,0xc001001a,0x1000000));
    assert(firmware_resume_suspend(&s) && ram[0x900000]==0x77);
    assert(!firmware_resume_suspend(&s));
    memset(&cpu,0,sizeof cpu);memset(&m.mtrr,0,sizeof m.mtrr);m.top_mem=0;
    ram[0x900000]=0x55; /* RAM persists and is not rolled back to capture time. */
    assert(firmware_resume_restore(&s));saved.ip=0x300;
    assert(!memcmp(&cpu,&saved,sizeof cpu) && !memcmp(&m.mtrr,&saved_mtrr,sizeof saved_mtrr));
    assert(m.top_mem==0x1000000 && ram[0x900000]==0x55 && m.cr0==&cpu.cr0);
    assert(!firmware_resume_capture(&s,&cpu,&m,0x400)); /* Write-once survives modeled resume. */
    assert(!firmware_resume_restore(&s));
    assert(firmware_resume_suspend(&s) && firmware_resume_restore(&s));
    firmware_resume_init(&s);assert(firmware_resume_capture(&s,&cpu,&m,0x400));
    const uint32_t *binding=m.cr0;m.cr0=NULL;before=s;
    assert(!firmware_resume_suspend(&s) && !memcmp(&s,&before,sizeof s));m.cr0=binding;
    assert(firmware_resume_suspend(&s));
    byte=0x66;assert(firmware_memory_write(&m,0x2000,&byte,1));
    saved=cpu;before=s;
    assert(!firmware_resume_restore(&s) && !memcmp(&s,&before,sizeof s) && !memcmp(&cpu,&saved,sizeof cpu));
    assert(ram[0x2000]==0); /* Restore must not silently discard post-quiesce dirty data. */
    assert(firmware_memory_cache(&m,true));
    assert(firmware_resume_restore(&s) && ram[0x2000]==0x66);
    free(ram);puts("Diagnostic firmware snapshot capture, quiesce, restore and rejection tests passed");
}
