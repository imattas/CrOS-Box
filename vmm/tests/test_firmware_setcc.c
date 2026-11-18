#include "x86_firmware.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t memory[512];static bool reject_write;
static bool read_memory(void *ctx,uint32_t a,void *b,size_t n) {
    (void)ctx;if(a>sizeof memory || n>sizeof memory-a)return false;
    memcpy(b,memory+a,n);return true;
}
static bool write_memory(void *ctx,uint32_t a,const void *b,size_t n) {
    (void)ctx;if(reject_write || a>sizeof memory || n>sizeof memory-a)return false;
    memcpy(memory+a,b,n);return true;
}
static uint8_t oracle(unsigned cc,uint32_t a,uint32_t b,uint64_t *flags) {
    uint8_t result=0;
#define CHECK(N,OP) case N: __asm__ volatile("cmpl %3,%2; " OP " %0; pushfq; popq %1":"=&q"(result),"=&r"(*flags):"r"(a),"r"(b):"cc","memory");break
    switch(cc) {
    CHECK(0,"seto");CHECK(1,"setno");CHECK(2,"setb");CHECK(3,"setae");
    CHECK(4,"sete");CHECK(5,"setne");CHECK(6,"setbe");CHECK(7,"seta");
    CHECK(8,"sets");CHECK(9,"setns");CHECK(10,"setp");CHECK(11,"setnp");
    CHECK(12,"setl");CHECK(13,"setge");CHECK(14,"setle");CHECK(15,"setg");
    }
#undef CHECK
    return result;
}
int main(void) {
    const uint32_t values[]={0,1,2,0x7fffffff,0x80000000,0xffffffff,0x12345678};
    struct x86_fw_bus bus={.read=read_memory,.write=write_memory};unsigned cases=0;
    for(unsigned cc=0;cc<16;cc++)for(unsigned ai=0;ai<7;ai++)for(unsigned bi=0;bi<7;bi++)
    for(unsigned dest=0;dest<3;dest++)for(unsigned prefix=0;prefix<2;prefix++) {
        uint64_t flags;uint8_t expected=oracle(cc,values[ai],values[bi],&flags);
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=true;
        s.flags=(uint32_t)(flags&0x8d5)|0x402;s.r[0]=0x12345678;
        unsigned n=0;if(prefix)memory[n++]=0x66;
        memory[n++]=0x0f;memory[n++]=(uint8_t)(0x90+cc);memory[n++]=dest==0?0xc0:dest==1?0xc4:0x05;
        if(dest==2){uint32_t address=0x100;memcpy(memory+n,&address,4);n+=4;memory[0x100]=99;}
        struct x86_fw_cpu before=s;
        assert(x86_fw_step(&s,&bus)==X86_FW_OK && s.ip==n);
        before.ip=n;
        if(dest==0)before.r[0]=(before.r[0]&~255u)|expected;
        else if(dest==1)before.r[0]=(before.r[0]&~0xff00u)|((uint32_t)expected<<8);
        else assert(memory[0x100]==expected);
        assert(!memcmp(&s,&before,sizeof s));cases++;
    }
    struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=true;
    const uint8_t code[]={0x0f,0x94,0x05,0,1,0,0};memcpy(memory,code,sizeof code);
    struct x86_fw_cpu before=s;memory[0x100]=99;reject_write=true;
    assert(x86_fw_step(&s,&bus)==X86_FW_MEMORY && !memcmp(&s,&before,sizeof s) && memory[0x100]==99);
    bus.write=NULL;assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    printf("SETcc: %u native-oracle cases, byte destinations, prefixes and rejection passed\n",cases);
}
