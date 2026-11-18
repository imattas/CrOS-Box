#include "firmware_resume.h"
#include <string.h>
void firmware_resume_init(struct firmware_resume *s) { memset(s,0,sizeof *s); }
static bool bound(const struct firmware_resume *s) {
    return s->captured && s->cpu && s->memory && s->memory->ram==s->ram &&
        s->memory->size==s->ram_size && s->memory->cr0==&s->cpu->cr0;
}
bool firmware_resume_capture(struct firmware_resume *s,struct x86_fw_cpu *cpu,struct firmware_memory *m,uint64_t entry) {
    if(s->captured || !cpu || !m || m->cr0!=&cpu->cr0 || entry>UINT32_MAX ||
       !(cpu->cr0&1) || (cpu->cr0&0x80000000u) || (cpu->flags&0x20000) ||
       !cpu->seg[X86_CS].db || cpu->seg[X86_CS].base || (cpu->seg[X86_CS].selector&3) ||
       entry>cpu->seg[X86_CS].limit || !firmware_memory_readable(m,(uint32_t)entry,1))return false;
    s->saved_cpu=*cpu;s->saved_cpu.ip=(uint32_t)entry;
    s->saved_mtrr=m->mtrr;s->saved_top_mem=m->top_mem;
    s->cpu=cpu;s->memory=m;s->ram=m->ram;s->ram_size=m->size;s->captured=true;s->suspended=false;
    return true;
}
bool firmware_resume_suspend(struct firmware_resume *s) {
    if(!bound(s) || s->suspended || !firmware_memory_cache(s->memory,true))return false;
    s->suspended=true;return true;
}
bool firmware_resume_restore(struct firmware_resume *s) {
    if(!bound(s) || !s->suspended)return false;
    /* Any post-quiesce memory access that allocated a line invalidates the
     * caller's quiescence guarantee. Do not discard later dirty data silently. */
    for(unsigned set=0;set<64;set++)for(unsigned way=0;way<8;way++)
        if(s->memory->cache[set][way].valid)return false;
    *s->cpu=s->saved_cpu;s->memory->mtrr=s->saved_mtrr;s->memory->top_mem=s->saved_top_mem;
    s->suspended=false;return true;
}
