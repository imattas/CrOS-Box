#include "x86_firmware.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct context { uint8_t memory[256];bool loaded,fenced;unsigned fences; };
static bool read_memory(void *ctx,uint32_t address,void *bytes,size_t size) {
    struct context *c=ctx;
    if(address>sizeof c->memory || size>sizeof c->memory-address)return false;
    memcpy(bytes,c->memory+address,size);
    if(address==0x80 && size==4)c->loaded=true;
    return true;
}
static bool fence(void *ctx) {
    struct context *c=ctx;
    if(!c->loaded)return false;
    c->fences++;c->fenced=true;return true;
}
static bool timestamp(void *ctx,uint64_t *value) {
    struct context *c=ctx;if(!c->fenced)return false;
    *value=42;return true;
}
int main(void) {
    struct context c={0};const uint8_t code[]={0xa1,0x80,0,0,0,0x0f,0xae,0xe8,0x0f,0x31};
    memcpy(c.memory,code,sizeof code);c.memory[0x80]=0x77;
    struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=5;s.seg[X86_CS].db=true;s.flags=0x8d7;
    struct x86_fw_bus bus={.context=&c,.read=read_memory,.tsc=timestamp};
    struct x86_fw_cpu before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    bus.load_fence=fence;
    assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s) && !c.fences);
    s.ip=0;assert(x86_fw_step(&s,&bus)==X86_FW_OK && c.loaded && s.r[0]==0x77);
    before=s;assert(x86_fw_step(&s,&bus)==X86_FW_OK && c.fences==1);
    before.ip=8;assert(!memcmp(&s,&before,sizeof s));
    assert(x86_fw_step(&s,&bus)==X86_FW_OK && s.r[0]==42 && s.flags==0x8d7);
    const uint8_t unsupported[]={0x28,0xf0,0xf8}; /* Memory form, MFENCE, SFENCE. */
    for(unsigned i=0;i<sizeof unsupported;i++) {
        s.ip=5;c.memory[7]=unsupported[i];before=s;
        assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s) && c.fences==1);
    }
    puts("LFENCE backend ordering, state preservation and rejection tests passed");
}
