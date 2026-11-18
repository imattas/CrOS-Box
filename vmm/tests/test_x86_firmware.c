#include "x86_firmware.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t memory[65536];
static unsigned posts;
static bool timestamp(void *ctx,uint64_t *value) {(void)ctx;*value=UINT64_C(0x123456789abcdef0);return true;}
static bool write_memory(void *ctx,uint32_t a,const void *p,size_t n) {
    (void)ctx;if(a>sizeof memory || n>sizeof memory-a)return false;
    memcpy(memory+a,p,n);return true;
}
static bool read_memory(void *ctx,uint32_t a,void *p,size_t n) {
    (void)ctx;if(a>sizeof memory || n>sizeof memory-a)return false;
    memcpy(p,memory+a,n);return true;
}
static bool out(void *ctx,uint16_t port,unsigned width,uint32_t value) {
    (void)ctx;assert(port==0x80 && width==1 && value==1);posts++;return true;
}
static void step(struct x86_fw_cpu *s,const struct x86_fw_bus *bus) {assert(x86_fw_step(s,bus)==X86_FW_OK);}
static void arithmetic_oracle(const struct x86_fw_bus *bus) {
    const uint32_t values[]={0,1,0x7fff,0x8000,0xffff,0x7fffffff,0x80000000,0xffffffff};
    for(unsigned wide=0;wide<2;wide++)for(unsigned sub=0;sub<2;sub++)
    for(unsigned i=0;i<8;i++)for(unsigned j=0;j<8;j++) {
        uint32_t native=values[i],b=values[j];uint64_t flags;
        if(sub) {
            if(wide)__asm__ volatile("subl %2,%0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory");
            else __asm__ volatile("subw %w2,%w0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory");
        } else {
            if(wide)__asm__ volatile("xorl %2,%0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory");
            else __asm__ volatile("xorw %w2,%w0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory");
        }
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.r[0]=values[i];s.r[3]=b;
        unsigned p=0;if(wide)memory[p++]=0x66;memory[p++]=sub?0x29:0x31;memory[p]=0xd8;
        step(&s,bus);assert(s.r[0]==native);
        unsigned defined=sub?0x8d5:0x8c5;assert((s.flags&defined)==(flags&defined));
    }
}
int main(void) {
    struct x86_fw_cpu s;struct x86_fw_bus bus={.read=read_memory,.out=out};
    x86_fw_reset(&s,0);assert(s.ip==0xfff0 && s.seg[X86_CS].selector==0xf000);
    memory[0xfff0]=0xe9;memory[0xfff1]=0x0d;memory[0xfff2]=0;
    step(&s,&bus);assert(s.ip==0);
    const uint8_t code[]={0xfa,0x66,0x89,0xc5,0xb0,1,0xe6,0x80,0x66,0x31,0xc0,
        0x0f,0x22,0xd8,0x8c,0xc8,0xc1,0xe0,4,0xbb,0x48,0,0x29,0xc3};
    memcpy(memory,code,sizeof code);s.r[0]=0x12345678;s.flags|=0x200;
    step(&s,&bus);assert(!(s.flags&0x200));
    step(&s,&bus);assert(s.r[5]==0x12345678);
    step(&s,&bus);assert(s.r[0]==0x12345601);
    step(&s,&bus);assert(posts==1);
    step(&s,&bus);assert(s.r[0]==0 && (s.flags&0x44)==0x44);
    step(&s,&bus);assert(s.cr3==0);
    step(&s,&bus);assert(s.r[0]==0xf000);
    step(&s,&bus);assert(s.r[0]==0 && (s.flags&1));
    step(&s,&bus);step(&s,&bus);assert(s.r[3]==0x48);
    struct x86_fw_cpu before=s;memory[s.ip]=0xf4;
    assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    x86_fw_reset(&s,0);s.ip=0;s.r[1]=0x8003;
    memory[0]=0xc1;memory[1]=0xe9;memory[2]=1;step(&s,&bus);
    assert(s.r[1]==0x4001 && (s.flags&0x801)==0x801);
    x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=true;s.r[0]=0x12345678;s.r[1]=2;s.r[7]=0x100;
    memory[0]=0xf3;memory[1]=0xab;memset(memory+0x100,0xa5,8);bus.write=write_memory;
    step(&s,&bus);assert(s.ip==0 && s.r[1]==1 && s.r[7]==0x104);
    const uint8_t expected[]={0x78,0x56,0x34,0x12};assert(!memcmp(memory+0x100,expected,4));
    s.seg[X86_ES].limit=0x103;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    assert(memory[0x104]==0xa5);s.seg[X86_ES].limit=0xffff;
    step(&s,&bus);assert(s.ip==2 && s.r[1]==0 && s.r[7]==0x108);
    assert(!memcmp(memory+0x104,expected,4));
    s.ip=0;s.r[1]=0;s.r[7]=0xffffffff;before=s;
    step(&s,&bus);assert(s.ip==2 && s.r[7]==before.r[7]); /* Zero count never accesses ES. */
    x86_fw_reset(&s,0);s.ip=0;s.r[1]=0x12340001;s.r[7]=0x56780104;s.r[0]=0xbeef;s.flags|=0x400;
    step(&s,&bus);assert(s.ip==2 && s.r[1]==0x12340000 && s.r[7]==0x56780102);
    assert(memory[0x104]==0xef && memory[0x105]==0xbe);
    s.ip=0;s.seg[X86_CS].db=true;s.seg[X86_ES].limit=UINT32_MAX;s.r[1]=1;s.r[7]=sizeof memory;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_MEMORY && !memcmp(&s,&before,sizeof s));
    /* Failed fetch is distinguishable from unsupported instruction. */
    s.seg[X86_CS].base=0x10000;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_MEMORY && !memcmp(&s,&before,sizeof s));
    /* Descriptor-table operand size and protected far jump use guest bytes. */
    x86_fw_reset(&s,0);s.ip=0x200;s.r[3]=0x80;
    const uint8_t transition[]={0x2e,0x66,0x0f,0x01,0x17,0x0f,0x20,0xc0,
        0x66,0x0d,1,0,0,0,0x0f,0x22,0xc0,0x66,0xea,0x20,0,0,0,8,0};
    memcpy(memory+0x200,transition,sizeof transition);
    const uint8_t gdtr[]={15,0,0,1,0,0};memcpy(memory+0x80,gdtr,6);
    const uint8_t descriptor[]={0xff,0xff,0,0,0x34,0x9b,0xcf,0x12};memcpy(memory+0x108,descriptor,8);
    step(&s,&bus);assert(s.gdt_base==0x100 && s.gdt_limit==15);
    step(&s,&bus);assert(s.r[0]==0x60000010);
    step(&s,&bus);step(&s,&bus);assert(s.cr0==0x60000011 && !s.seg[X86_CS].db);
    before=s;memory[0x10d]&=0x7f;
    assert(x86_fw_step(&s,&bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    memory[0x10d]|=0x80;step(&s,&bus);
    assert(s.ip==0x20 && s.seg[X86_CS].base==0x12340000 && s.seg[X86_CS].db);
    assert(s.seg[X86_CS].selector==8 && s.seg[X86_CS].limit==UINT32_MAX);
    x86_fw_reset(&s,0);s.ip=0;memory[0]=0x0f;memory[1]=0x22;memory[2]=0xc0;
    s.r[0]=0x60000000;step(&s,&bus);assert(s.cr0==0x60000010); /* ET is fixed one. */
    s.ip=0;s.r[0]=0x20000010;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    for(unsigned near=0;near<2;near++) {
        x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].limit=0x10;
        memory[0]=near?0xe9:0xeb;memory[1]=0x20;memory[2]=0;before=s;
        assert(x86_fw_step(&s,&bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    }
    arithmetic_oracle(&bus);
    x86_fw_reset(&s,0);s.ip=0;s.r[0]=0x89abcdef;s.fp_status=0x7800;s.fp[2].significand=UINT64_MAX;
    memory[0]=0x0f;memory[1]=0x6e;memory[2]=0xd0; /* EAX -> MM2 */
    step(&s,&bus);assert(s.fp[2].significand==0x89abcdef && s.fp[2].sign_exponent==0xffff);
    assert(s.fp_tag==0 && s.fp_status==0x4000);
    s.ip=0;memory[1]=0x7e;memory[2]=0xd3; /* MM2 -> EBX */
    step(&s,&bus);assert(s.r[3]==0x89abcdef);
    s.ip=0;s.cr0|=8;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    s.cr0=(s.cr0&~8u)|4;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    s.cr0&=~4u;s.fp_status=1;s.fp_control&=~1u;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    x86_fw_reset(&s,0);s.ip=0;memory[0]=0x66;memory[1]=0x0f;memory[2]=0x6e;memory[3]=0xc0;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    x86_fw_reset(&s,0);s.ip=0;memory[0]=0x0f;memory[1]=0x31;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    bus.tsc=timestamp;step(&s,&bus);
    assert(s.r[0]==0x9abcdef0 && s.r[2]==0x12345678 && s.ip==2 && s.flags==2);
    x86_fw_reset(&s,0);s.ip=0;memory[0]=0x0f;memory[1]=0x20;memory[2]=0xe0;
    step(&s,&bus);assert(s.r[0]==0);
    s.ip=0;memory[1]=0x22;s.r[0]=0x200;step(&s,&bus);assert(s.cr4==0x200);
    s.ip=0;s.r[0]=0x20;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    puts("Firmware CPU reset jump, register widths, flags, I/O and failure tests passed");
}
