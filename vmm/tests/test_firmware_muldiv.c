#include "x86_firmware.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t memory[4096];
static bool read_memory(void *ctx,uint32_t address,void *bytes,size_t size) {
    (void)ctx;if(address>sizeof memory || size>sizeof memory-address)return false;
    memcpy(bytes,memory+address,size);return true;
}
static void init(struct x86_fw_cpu *s) {
    x86_fw_reset(s,0);s->ip=0;s->seg[X86_CS].db=true;s->flags=0x8d7;
}
static const uint32_t inputs[]={0,1,0xffffffff,0x80000000,0x7fffffff,0x8000,0x7fff,0x12345678};
static void multiply(const struct x86_fw_bus *bus) {
    for(unsigned word=0;word<2;word++)for(unsigned short_imm=0;short_imm<2;short_imm++)
    for(unsigned mem=0;mem<2;mem++)for(unsigned a=0;a<8;a++)for(unsigned b=0;b<8;b++) {
        unsigned width=word?2:4;
        uint32_t source=inputs[a],operand=short_imm?(uint32_t)(int32_t)(int8_t)inputs[b]:inputs[b];
        uint32_t native=word?0xa5a50000u|(source&0xffff):source;uint64_t flags;
        if(word)__asm__ volatile("imulw %w2,%w0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(operand):"cc","memory");
        else __asm__ volatile("imull %2,%0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(operand):"cc","memory");
        struct x86_fw_cpu s;init(&s);s.r[0]=0xa5a51234;s.r[3]=source;
        unsigned n=0;if(word)memory[n++]=0x66;memory[n++]=short_imm?0x6b:0x69;memory[n++]=mem?0x05:0xc3;
        if(mem){uint32_t address=0x200;memcpy(memory+n,&address,4);n+=4;memcpy(memory+address,&source,4);}
        unsigned immediate_bytes=short_imm?1:width;
        for(unsigned k=0;k<immediate_bytes;k++)memory[n++]=(uint8_t)(operand>>(k*8));
        assert(x86_fw_step(&s,bus)==X86_FW_OK && s.ip==n && s.r[0]==native);
        assert((s.flags&0x801)==(flags&0x801));
        assert((s.flags&~0x801u)==(0x8d7u&~0x801u)); /* Undefined flags retained. */
    }
}
static void divide(const struct x86_fw_bus *bus) {
    for(unsigned width=1;width<=4;width*=2)for(unsigned mem=0;mem<2;mem++)
    for(unsigned a=0;a<8;a++)for(unsigned b=0;b<8;b++)for(unsigned c=0;c<8;c++) {
        uint32_t mask=width==4?UINT32_MAX:width==2?0xffff:255;
        uint32_t divisor=(inputs[c]&mask)|1,high=(inputs[b]&mask)%divisor;
        uint32_t eax=width==4?inputs[a]:0xa5a50000u|(inputs[a]&mask);
        uint32_t edx=width==4?high:0x5a5a0000u|high;
        if(width==1)eax|=high<<8;
        struct x86_fw_cpu s;init(&s);s.r[0]=eax;s.r[2]=edx;s.r[1]=divisor;
        if(width==4)__asm__ volatile("divl %%ecx":"+a"(eax),"+d"(edx):"c"(divisor):"cc");
        else if(width==2)__asm__ volatile("divw %%cx":"+a"(eax),"+d"(edx):"c"(divisor):"cc");
        else __asm__ volatile("divb %%cl":"+a"(eax):"c"(divisor):"cc");
        unsigned n=0;if(width==2)memory[n++]=0x66;memory[n++]=width==1?0xf6:0xf7;
        memory[n++]=mem?0x35:0xf1;
        if(mem){uint32_t address=0x200;memcpy(memory+n,&address,4);n+=4;memcpy(memory+address,&divisor,4);}
        assert(x86_fw_step(&s,bus)==X86_FW_OK && s.ip==n && s.r[0]==eax && s.r[2]==edx && s.flags==0x8d7);
    }
    for(unsigned width=1;width<=4;width*=2)for(unsigned zero=0;zero<2;zero++) {
        struct x86_fw_cpu s;init(&s);s.r[0]=width==1?0x100:0;s.r[2]=1;s.r[1]=zero?0:1;
        unsigned n=0;if(width==2)memory[n++]=0x66;memory[n++]=width==1?0xf6:0xf7;memory[n++]=0xf1;
        struct x86_fw_cpu before=s;
        assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    }
}
static void failed_memory(const struct x86_fw_bus *bus) {
    for(unsigned div=0;div<2;div++) {
        struct x86_fw_cpu s;init(&s);s.r[0]=99;s.r[2]=0;
        memory[0]=div?0xf7:0x69;memory[1]=div?0x35:0x05;
        uint32_t address=sizeof memory,immediate=200;
        memcpy(memory+2,&address,4);memcpy(memory+6,&immediate,4);
        s.seg[X86_DS].limit=UINT32_MAX;struct x86_fw_cpu before=s;
        assert(x86_fw_step(&s,bus)==X86_FW_MEMORY && !memcmp(&s,&before,sizeof s));
        s.seg[X86_DS].limit=0x1ff;before=s;
        assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    }
}
static int64_t signed_value(uint32_t value,unsigned width) {
    uint64_t modulus=UINT64_C(1)<<(width*8);
    value&=(uint32_t)(modulus-1);
    return (int64_t)value-((value&(modulus>>1))?(int64_t)modulus:0);
}
static void signed_divide(const struct x86_fw_bus *bus) {
    const uint32_t values[]={0,1,0xffffffff,0x80000000,0x7fffffff,0x8000,0x7fff,0x80,0x7f,0x12345678};
    for(unsigned width=1;width<=4;width*=2)for(unsigned mem=0;mem<2;mem++)
    for(unsigned a=0;a<10;a++)for(unsigned b=0;b<10;b++) {
        int64_t quotient=signed_value(values[a],width),divisor=signed_value(values[b],width);
        if(!divisor)continue;
        int64_t dividend=quotient*divisor,remainder=(divisor<0?-divisor:divisor)-1;
        dividend+=dividend<0?-remainder:remainder;
        uint64_t bits=(uint64_t)dividend;
        uint32_t eax=width==4?(uint32_t)bits:0xa5a50000u|(uint32_t)(bits&0xffff);
        uint32_t edx=width==4?(uint32_t)(bits>>32):0x5a5a0000u|(uint32_t)((bits>>16)&0xffff);
        struct x86_fw_cpu s;init(&s);s.r[0]=eax;s.r[2]=edx;s.r[1]=(uint32_t)divisor;
        uint32_t source=(uint32_t)divisor;
        if(width==4)__asm__ volatile("idivl %%ecx":"+a"(eax),"+d"(edx):"c"(source):"cc");
        else if(width==2)__asm__ volatile("idivw %%cx":"+a"(eax),"+d"(edx):"c"(source):"cc");
        else __asm__ volatile("idivb %%cl":"+a"(eax):"c"(source):"cc");
        unsigned n=0;if(width==2)memory[n++]=0x66;memory[n++]=width==1?0xf6:0xf7;memory[n++]=mem?0x3d:0xf9;
        if(mem){uint32_t address=0x200;memcpy(memory+n,&address,4);n+=4;memcpy(memory+address,&source,4);}
        assert(x86_fw_step(&s,bus)==X86_FW_OK && s.ip==n && s.r[0]==eax && s.r[2]==edx && s.flags==0x8d7);
    }
    for(unsigned width=1;width<=4;width*=2)for(unsigned zero=0;zero<2;zero++) {
        struct x86_fw_cpu s;init(&s);s.r[1]=zero?0:UINT32_MAX;s.r[2]=UINT32_MAX;
        s.r[0]=width==1?0xff80:width==2?0x8000:0x80000000;
        unsigned n=0;if(width==2)memory[n++]=0x66;memory[n++]=width==1?0xf6:0xf7;memory[n++]=0xf9;
        struct x86_fw_cpu before=s;
        assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    }
    struct x86_fw_cpu s;init(&s);s.r[0]=0;s.r[2]=0x80000000;s.r[1]=UINT32_MAX;
    memory[0]=0xf7;memory[1]=0xf9;struct x86_fw_cpu before=s;
    assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
}
static void sign_extend(const struct x86_fw_bus *bus) {
    for(unsigned word=0;word<2;word++)for(unsigned i=0;i<8;i++) {
        uint32_t eax=inputs[i],edx=0xa5a51234;
        struct x86_fw_cpu s;init(&s);s.r[0]=eax;s.r[2]=edx;
        if(word)__asm__ volatile("cwd":"+d"(edx):"a"(eax));
        else __asm__ volatile("cdq":"=d"(edx):"a"(eax));
        unsigned n=0;if(word)memory[n++]=0x66;memory[n++]=0x99;
        assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[2]==edx && s.r[0]==eax && s.flags==0x8d7);
    }
}
int main(void) {
    const struct x86_fw_bus bus={.read=read_memory};
    multiply(&bus);divide(&bus);failed_memory(&bus);sign_extend(&bus);signed_divide(&bus);
    puts("Native IMUL, DIV, IDIV, CWD/CDQ comparisons, divide errors and memory rejection tests passed");
}
