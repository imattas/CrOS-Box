#include "x86_firmware.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t memory[1024];
static bool reject_write;
static bool read_memory(void *ctx,uint32_t address,void *bytes,size_t size) {
    (void)ctx;if(address>sizeof memory || size>sizeof memory-address)return false;
    memcpy(bytes,memory+address,size);return true;
}
static bool write_memory(void *ctx,uint32_t address,const void *bytes,size_t size) {
    (void)ctx;if(reject_write || address>sizeof memory || size>sizeof memory-address)return false;
    memcpy(memory+address,bytes,size);return true;
}
static void init(struct x86_fw_cpu *s,unsigned carry) {
    x86_fw_reset(s,0);s->ip=0;s->seg[X86_CS].db=true;s->flags=0xcd6|carry;
}
static uint32_t native(unsigned sub,unsigned width,uint32_t a,uint32_t b,unsigned carry,uint64_t *flags) {
#define RUN(OP,SUFFIX,A,B) __asm__ volatile("btl $0,%3; " OP SUFFIX " " B "," A "; pushfq; popq %1" : "+r"(a),"=&r"(*flags):"r"(b),"r"(carry):"cc","memory")
    if(sub) {
        if(width==1)RUN("sbb","b","%b0","%b2");
        else if(width==2)RUN("sbb","w","%w0","%w2");
        else RUN("sbb","l","%0","%2");
    } else {
        if(width==1)RUN("adc","b","%b0","%b2");
        else if(width==2)RUN("adc","w","%w0","%w2");
        else RUN("adc","l","%0","%2");
    }
    return a;
#undef RUN
}
static const uint32_t inputs[]={0,1,15,16,0x7f,0x80,0xff,0x7fff,0x8000,0xffff,0x7fffffff,0x80000000,0xffffffff,0x12345678};
int main(void) {
    struct x86_fw_bus bus={.read=read_memory,.write=write_memory};unsigned cases=0;
    /* Both directions, register/memory, accumulator and group immediates. */
    for(unsigned sub=0;sub<2;sub++)for(unsigned width=1;width<=4;width*=2)
    for(unsigned carry=0;carry<2;carry++)for(unsigned form=0;form<9;form++)
    for(unsigned ai=0;ai<sizeof inputs/sizeof *inputs;ai++)for(unsigned bi=0;bi<sizeof inputs/sizeof *inputs;bi++) {
        if(width==1 && form>=7)continue;
        uint32_t mask=width==4?UINT32_MAX:width==2?0xffff:255;
        uint32_t a=0xa5a50000u|(inputs[ai]&mask),b=inputs[bi];
        if(width==4)a=inputs[ai];
        if(form>=7)b=(uint32_t)(int32_t)(int8_t)b;
        uint64_t flags;uint32_t expected=native(sub,width,a,b,carry,&flags);
        struct x86_fw_cpu s;init(&s,carry);s.r[0]=a;s.r[1]=b;
        memset(memory,0,sizeof memory);unsigned n=0;
        if(width==2)memory[n++]=0x66;
        bool mem=form==2 || form==3 || form==6 || form==8;
        bool to_reg=form==1 || form==3;
        if(form<4) {
            memory[n++]=(uint8_t)(0x10+sub*8+(width!=1)+(to_reg?2:0));
            memory[n++]=mem?(to_reg?0x05:0x0d):(to_reg?0xc1:0xc8);
        } else if(form==4)memory[n++]=(uint8_t)(0x14+sub*8+(width!=1));
        else {
            memory[n++]=form>=7?0x83:width==1?0x80:0x81;
            memory[n++]=(uint8_t)((mem?0x05:0xc0)|((2+sub)<<3));
        }
        if(mem) {uint32_t address=0x200;memcpy(memory+n,&address,4);n+=4;uint32_t value=to_reg?b:a;memcpy(memory+address,&value,4);}
        if(form>=4)for(unsigned k=0;k<(form>=7?1:width);k++)memory[n++]=(uint8_t)(b>>(k*8));
        assert(x86_fw_step(&s,&bus)==X86_FW_OK && s.ip==n);
        uint32_t result=s.r[0];if(mem && !to_reg) {memcpy(&result,memory+0x200,4);assert(s.r[0]==a);}
        assert(result==expected && s.r[1]==b);
        assert((s.flags&0x8d5)==(flags&0x8d5));
        assert((s.flags&~0x8d5u)==((0xcd6|carry)&~0x8d5u));cases++;
    }
    /* Timer code next needs SUB register,r/m. Incoming CF must be ignored. */
    for(unsigned width=1;width<=4;width*=2)for(unsigned mem=0;mem<2;mem++)
    for(unsigned ai=0;ai<sizeof inputs/sizeof *inputs;ai++)for(unsigned bi=0;bi<sizeof inputs/sizeof *inputs;bi++) {
        uint32_t a=inputs[ai],b=inputs[bi];uint64_t flags;
        uint32_t expected=native(1,width,a,b,0,&flags);
        struct x86_fw_cpu s;init(&s,1);s.r[0]=a;s.r[1]=b;
        unsigned n=0;if(width==2)memory[n++]=0x66;
        memory[n++]=width==1?0x2a:0x2b;memory[n++]=mem?0x05:0xc1;
        if(mem){uint32_t address=0x200;memcpy(memory+n,&address,4);n+=4;memcpy(memory+address,&b,4);}
        assert(x86_fw_step(&s,&bus)==X86_FW_OK && s.r[0]==expected && s.r[1]==b && s.ip==n);
        assert((s.flags&0x8d5)==(flags&0x8d5));
        assert((s.flags&~0x8d5u)==(0xcd7&~0x8d5u));
        /* CMP uses the same subtraction flags without storing the result. */
        init(&s,1);s.r[0]=a;s.r[1]=b;memory[width==2?1:0]=width==1?0x3a:0x3b;
        struct x86_fw_cpu before=s;
        assert(x86_fw_step(&s,&bus)==X86_FW_OK && s.ip==n);
        before.ip=n;before.flags=(before.flags&~0x8d5u)|(uint32_t)(flags&0x8d5);
        assert(!memcmp(&s,&before,sizeof s));
    }
    /* INC/DEC byte forms preserve incoming CF while updating other flags. */
    for(unsigned dec=0;dec<2;dec++)for(unsigned carry=0;carry<2;carry++)
    for(unsigned mem=0;mem<2;mem++)for(unsigned value=0;value<256;value++) {
        uint32_t a=0x12345600|value;uint64_t flags;
        uint32_t expected=native(dec,1,a,1,0,&flags);
        struct x86_fw_cpu s;init(&s,carry);s.r[0]=a;
        memory[0]=0xfe;memory[1]=(uint8_t)((mem?0x05:0xc0)|(dec<<3));
        unsigned n=2;if(mem){uint32_t address=0x200;memcpy(memory+n,&address,4);n+=4;memcpy(memory+address,&a,4);}
        assert(x86_fw_step(&s,&bus)==X86_FW_OK && s.ip==n);
        uint32_t result=s.r[0];if(mem){memcpy(&result,memory+0x200,4);assert(s.r[0]==a);}
        assert(result==expected && (s.flags&0x8d4)==(flags&0x8d4) && (s.flags&1)==carry);
        assert((s.flags&~0x8d5u)==((0xcd6|carry)&~0x8d5u));
    }
    /* AH destination, AL source, preserving all other register bits. */
    struct x86_fw_cpu s;init(&s,1);s.r[0]=0x12347fff;
    memory[0]=0x10;memory[1]=0xc4;
    assert(x86_fw_step(&s,&bus)==X86_FW_OK && s.r[0]==0x12347fff && (s.flags&1));
    /* Rejected memory read/write leaves CPU and destination unchanged. */
    for(unsigned sub=0;sub<2;sub++)for(unsigned fail_read=0;fail_read<2;fail_read++) {
        init(&s,1);s.r[1]=UINT32_MAX;uint32_t address=fail_read?sizeof memory:0x200;
        memory[0]=(uint8_t)(0x11+sub*8);memory[1]=0x0d;memcpy(memory+2,&address,4);
        uint8_t saved[sizeof memory];memcpy(saved,memory,sizeof memory);struct x86_fw_cpu before=s;
        reject_write=!fail_read;
        assert(x86_fw_step(&s,&bus)==X86_FW_MEMORY);
        assert(!memcmp(&s,&before,sizeof s) && !memcmp(memory,saved,sizeof memory));
    }
    printf("ADC/SBB: %u native-oracle cases, high-byte and failure atomicity passed\n",cases);
}
