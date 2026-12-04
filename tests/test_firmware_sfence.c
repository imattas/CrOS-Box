#include "x86_firmware.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct state { uint8_t code[16]; uint32_t pending,visible; bool queued,allow; unsigned fences,flushes; };
static bool read_mem(void *c,uint32_t a,void *out,size_t n) {
    struct state *s=c;
    if(a==0x80 && n==4) { if(s->queued)return false;memcpy(out,&s->visible,4);return true; }
    if(a>sizeof s->code || n>sizeof s->code-a)return false;
    memcpy(out,s->code+a,n);return true;
}
static bool write_mem(void *c,uint32_t a,const void *in,size_t n) {
    struct state *s=c;if(a!=0x80 || n!=4 || s->queued)return false;
    memcpy(&s->pending,in,4);s->queued=true;return true;
}
static bool fence(void *c) {
    struct state *s=c;if(!s->allow)return false;
    if(s->queued){s->visible=s->pending;s->queued=false;}s->fences++;return true;
}
static bool flush(void *c,bool wb) { (void)wb;((struct state *)c)->flushes++;return true; }

int main(void) {
    struct state s={.code={0xa3,0x80,0,0,0,0x0f,0xae,0xf8,0xa1,0x80,0,0,0}};
    struct x86_fw_cpu cpu;x86_fw_reset(&cpu,0);cpu.ip=0;cpu.seg[X86_CS].db=true;cpu.r[0]=0x12345678;cpu.flags=0x8d7;
    struct x86_fw_bus bus={.context=&s,.read=read_mem,.write=write_mem,.cache=flush};
    assert(x86_fw_step(&cpu,&bus)==X86_FW_OK && s.queued && s.visible==0);
    struct x86_fw_cpu before=cpu;
    assert(x86_fw_step(&cpu,&bus)==X86_FW_UNSUPPORTED && !memcmp(&before,&cpu,sizeof cpu));
    struct state saved=s;bus.store_fence=fence;
    assert(x86_fw_step(&cpu,&bus)==X86_FW_UNSUPPORTED && !memcmp(&before,&cpu,sizeof cpu) && !memcmp(&s,&saved,sizeof s));
    s.allow=true;assert(x86_fw_step(&cpu,&bus)==X86_FW_OK && s.fences==1 && !s.queued && s.visible==0x12345678 && !s.flushes);
    before.ip=8;assert(!memcmp(&before,&cpu,sizeof cpu));
    cpu.r[0]=0;assert(x86_fw_step(&cpu,&bus)==X86_FW_OK && cpu.r[0]==0x12345678);
    /* Only the architectural SFENCE encoding is accepted; reserved variants stay explicit stops. */
    for(unsigned modrm=0xf9;modrm<=0xff;modrm++) {
        cpu.ip=5;s.code[7]=(uint8_t)modrm;before=cpu;
        assert(x86_fw_step(&cpu,&bus)==X86_FW_UNSUPPORTED && !memcmp(&before,&cpu,sizeof cpu));
    }
    puts("SFENCE store ordering, failure atomicity, reserved encodings and no cache flush passed");
}
