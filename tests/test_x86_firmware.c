#include "x86_firmware.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t memory[65536];
static unsigned posts;
static bool read_memory(void *,uint32_t,void *,size_t);
static void absolute_mov_tests(struct x86_fw_bus *bus) {
    for(unsigned data32=0;data32<2;data32++)for(unsigned addr32=0;addr32<2;addr32++)for(unsigned byte=0;byte<2;byte++) {
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.r[0]=0x89abcdef;s.seg[X86_DS].base=0x100;s.flags=0x8d7;
        unsigned p=0;if(data32)memory[p++]=0x66;if(addr32)memory[p++]=0x67;
        unsigned opcode=p;memory[p++]=byte?0xa2:0xa3;memory[p++]=0;memory[p++]=2;
        if(addr32){memory[p++]=0;memory[p++]=0;}
        memset(memory+0x300,0xa5,4);
        assert(x86_fw_step(&s,bus)==X86_FW_OK && s.ip==p && s.flags==0x8d7);
        unsigned width=byte?1:data32?4:2;
        assert(memory[0x300]==0xef);if(width>1)assert(memory[0x301]==0xcd);
        if(width==4)assert(memory[0x302]==0xab && memory[0x303]==0x89);
        else assert(memory[0x300+width]==0xa5);
        s.ip=0;s.r[0]=0x76543210;memory[opcode]-=2;
        assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[0]==(byte?0x765432ef:data32?0x89abcdef:0x7654cdef));
        s.ip=0;s.seg[X86_DS].limit=0x1ff;struct x86_fw_cpu before=s;
        assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    }
}
static bool reject_write(void *ctx,uint32_t address,const void *bytes,size_t size) {
    (void)ctx;(void)address;(void)bytes;(void)size;return false;
}
static void bit_scan_tests(const struct x86_fw_bus *bus) {
    for(unsigned wide=0;wide<2;wide++)for(unsigned reverse=0;reverse<2;reverse++)
    for(unsigned bit=0;bit<(wide?32u:16u);bit++) {
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=wide;s.r[0]=0xabcd1234;
        s.r[3]=1u<<bit;s.flags=0x8d7;memory[0]=0x0f;memory[1]=reverse?0xbd:0xbc;memory[2]=0xc3;
        assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[0]==(wide?bit:0xabcd0000u|bit) && !(s.flags&0x40));
        s.ip=0;s.r[3]=0;uint32_t saved=s.r[0];
        assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[0]==saved && (s.flags&0x40));
    }
    struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=true;s.r[3]=0x200;
    memory[0]=0x0f;memory[1]=0xbd;memory[2]=0x4b;memory[3]=4;
    uint32_t source=0x20000008;memcpy(memory+0x204,&source,4);
    assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[1]==29);
    s.ip=0;memory[1]=0xbc;assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[1]==3);
    s.ip=0;memory[0]=0xf7;memory[1]=0xdb;s.r[3]=0x80000000;
    assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[3]==0x80000000 && (s.flags&0x801)==0x801);
    s.ip=0;s.r[3]=0;assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[3]==0 && (s.flags&0x841)==0x40);
    s.ip=0;memory[0]=0x41;s.r[1]=0x7fffffff;s.flags=3;
    assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[1]==0x80000000 && (s.flags&0x801)==0x801);
    s.ip=0;memory[0]=0x30;memory[1]=0xe0;s.r[0]=0x12345678;
    assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[0]==0x1234562e && !(s.flags&0x801));
}
static void memory_arithmetic_tests(struct x86_fw_bus *bus) {
    struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=s.seg[X86_SS].db=true;s.r[4]=0x100;s.flags=0x8d7;
    const uint8_t code[]={0xff,0x74,0x24,4,0xff,0x54,0x24,8};memcpy(memory,code,sizeof code);
    uint32_t value=0x20;memcpy(memory+0x104,&value,4);
    assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[4]==0xfc && s.ip==4 && s.flags==0x8d7);
    assert(!memcmp(memory+0xfc,&value,4));
    assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[4]==0xf8 && s.ip==0x20);
    assert(memory[0xf8]==8); /* CALL target read with pre-push ESP. */
    s.ip=4;s.r[4]=0xfc;s.seg[X86_CS].limit=0x10;struct x86_fw_cpu before=s;memory[0xf8]=0xa5;
    assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s) && memory[0xf8]==0xa5);
    s.seg[X86_CS].limit=0xffff;s.ip=0;s.r[4]=sizeof memory-4;before=s;
    assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    s.seg[X86_SS].limit=UINT32_MAX;before=s;
    assert(x86_fw_step(&s,bus)==X86_FW_MEMORY && !memcmp(&s,&before,sizeof s));
    s.ip=0;s.r[3]=0x200;s.r[0]=1;s.flags=3;
    const uint8_t alu[]={0x83,0x43,4,0xff,0x39,0x43,4,0xff,0x43,4,0x29,0x43,4};memcpy(memory,alu,sizeof alu);
    value=0;memcpy(memory+0x204,&value,4);
    assert(x86_fw_step(&s,bus)==X86_FW_OK && memory[0x204]==0xff && (s.flags&0x80));
    assert(x86_fw_step(&s,bus)==X86_FW_OK && memory[0x204]==0xff && !(s.flags&1));
    s.flags|=1;assert(x86_fw_step(&s,bus)==X86_FW_OK && memory[0x204]==0 && (s.flags&0x41)==0x41);
    assert(x86_fw_step(&s,bus)==X86_FW_OK && memory[0x204]==0xff && (s.flags&1));
    s.ip=0;s.r[3]=sizeof memory-4;s.seg[X86_DS].limit=UINT32_MAX;before=s;
    assert(x86_fw_step(&s,bus)==X86_FW_MEMORY && !memcmp(&s,&before,sizeof s));
    s.ip=0;s.r[3]=0x200;s.flags=0x8d7;before=s;value=0x76543210;memcpy(memory+0x204,&value,4);
    struct x86_fw_bus rejected=*bus;rejected.write=reject_write;
    assert(x86_fw_step(&s,&rejected)==X86_FW_MEMORY && !memcmp(&s,&before,sizeof s));
    assert(!memcmp(memory+0x204,&value,4));
    s.ip=4;rejected.write=NULL;assert(x86_fw_step(&s,&rejected)==X86_FW_OK); /* CMP needs no writer. */
    s.ip=0;s.r[4]=0x100;s.seg[X86_SS].db=true;
    const uint8_t push_word[]={0x66,0xff,0x34,0x24};memcpy(memory,push_word,sizeof push_word);
    value=0x11223344;memcpy(memory+0x100,&value,4);
    assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[4]==0xfe && memory[0xfe]==0x44 && memory[0xff]==0x33);
    s.ip=0;s.r[0]=0x40;memory[0]=0xff;memory[1]=0xe0;value=s.r[4];
    assert(x86_fw_step(&s,bus)==X86_FW_OK && s.ip==0x40 && s.r[4]==value);
}
static bool cache_operation(void *ctx,bool writeback) {
    unsigned *value=ctx;if(*value==99)return false;*value=writeback?2:1;return true;
}
static void cache_instruction_tests(void) {
    for(unsigned writeback=0;writeback<2;writeback++) {
        unsigned value=99;struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].limit=1;s.flags=0x8d7;
        struct x86_fw_bus bus={.context=&value,.read=read_memory};
        memory[0]=0x0f;memory[1]=writeback?0x09:0x08;struct x86_fw_cpu before=s;
        assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
        bus.cache=cache_operation;
        assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s) && value==99);
        value=0;assert(x86_fw_step(&s,&bus)==X86_FW_OK && value==(writeback?2u:1u));
        before.ip=2;assert(!memcmp(&s,&before,sizeof s));
    }
}
static bool rdmsr(void *ctx,uint32_t index,uint64_t *value) {
    *value=*(uint64_t *)ctx;return index==0x250;
}
static bool wrmsr(void *ctx,uint32_t index,uint64_t value) {
    if(index!=0x250)return false;*(uint64_t *)ctx=value;return true;
}
static void msr_tests(void) {
    uint64_t state=UINT64_C(0xfedcba9876543210);
    struct x86_fw_bus bus={.context=&state,.read=read_memory,.rdmsr=rdmsr,.wrmsr=wrmsr};
    struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.r[1]=0x250;s.flags=0x8d7;s.seg[X86_CS].limit=1;
    memory[0]=0x0f;memory[1]=0x32;
    assert(x86_fw_step(&s,&bus)==X86_FW_OK && s.r[0]==0x76543210 && s.r[2]==0xfedcba98 && s.ip==2);
    assert(s.flags==0x8d7 && s.r[1]==0x250);
    s.ip=0;s.r[0]=0x12345678;s.r[2]=0x9abcdef0;memory[1]=0x30;
    assert(x86_fw_step(&s,&bus)==X86_FW_OK && state==UINT64_C(0x9abcdef012345678));
    for(unsigned read=0;read<2;read++)for(unsigned absent=0;absent<2;absent++) {
        s.ip=0;s.r[1]=0x251;memory[1]=read?0x32:0x30;
        bus.rdmsr=absent?NULL:rdmsr;bus.wrmsr=absent?NULL:wrmsr;
        struct x86_fw_cpu before=s;
        assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
        assert(state==UINT64_C(0x9abcdef012345678));
    }
}
static void immediate_store_tests(const struct x86_fw_bus *bus) {
    struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=true;s.r[3]=0x100;s.flags=0x8d7;
    const uint8_t bytes[]={0xc7,0x43,8,0x78,0x56,0x34,0x12};memcpy(memory,bytes,sizeof bytes);
    memset(memory+0x108,0xa5,4);
    assert(x86_fw_step(&s,bus)==X86_FW_OK && s.ip==7 && s.flags==0x8d7);
    assert(!memcmp(memory+0x108,bytes+3,4));
    s.ip=0;s.seg[X86_DS].limit=0x10a;struct x86_fw_cpu before=s;memset(memory+0x108,0xa5,4);
    assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s) && memory[0x108]==0xa5);
    s.seg[X86_DS].limit=0xffff;s.ip=0;memory[1]=0x4b;before=s;
    assert(x86_fw_step(&s,bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    s.ip=0;memory[0]=0xc6;memory[1]=0xc4;memory[2]=0x80;s.r[0]=0x12345678;
    assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[0]==0x12348078);
    s.ip=0;memory[0]=0x66;memory[1]=0xc7;memory[2]=0xc0;memory[3]=0x34;memory[4]=0x12;
    assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[0]==0x12341234);
    s.ip=0;memcpy(memory,bytes,sizeof bytes);s.r[3]=sizeof memory;s.seg[X86_DS].limit=UINT32_MAX;before=s;
    assert(x86_fw_step(&s,bus)==X86_FW_MEMORY && !memcmp(&s,&before,sizeof s));
}
static bool cpuid(void *ctx,uint32_t leaf,uint32_t subleaf,uint32_t result[4]) {
    (void)ctx;result[0]=0x87654321;result[1]=0x12345678;result[2]=0xabcdef01;result[3]=0xfedcba98;
    return leaf==0x80000008 && subleaf==0x12345678;
}
static void cpuid_tests(void) {
    struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.flags=0x8d7;
    struct x86_fw_bus bus={.read=read_memory};
    memory[0]=0x0f;memory[1]=0xa2;s.seg[X86_CS].limit=1;
    s.r[0]=0x80000008;s.r[1]=0x12345678;s.r[4]=0x100;
    struct x86_fw_cpu before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    bus.cpuid=cpuid;assert(x86_fw_step(&s,&bus)==X86_FW_OK);
    assert(s.r[0]==0x87654321 && s.r[3]==0x12345678 && s.r[1]==0xabcdef01 && s.r[2]==0xfedcba98);
    assert(s.ip==2 && s.flags==before.flags && s.r[4]==before.r[4]);
    s.ip=0;s.r[0]=1;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
}
static void extension_tests(const struct x86_fw_bus *bus) {
    for(unsigned sign=0;sign<2;sign++)for(unsigned positive=0;positive<2;positive++)
    for(unsigned wide=0;wide<2;wide++)for(unsigned word=0;word<2;word++)for(unsigned src=0;src<8;src++) {
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.flags=0x8d7;s.seg[X86_CS].db=wide;
        for(unsigned r=0;r<8;r++)s.r[r]=(positive?0xaabb0070u:0xaabb80feu) + r;
        uint32_t original=s.r[2],value=word?s.r[src]&0xffff:src<4?s.r[src]&255:(s.r[src-4]>>8)&255;
        if(sign) {
            if(word)__asm__ volatile("movswl %w1,%0":"=r"(value):"r"(value));
            else __asm__ volatile("movsbl %b1,%0":"=r"(value):"q"(value));
        }
        memory[0]=0x0f;memory[1]=(uint8_t)((word?0xb7:0xb6)+(sign?8:0));memory[2]=(uint8_t)(0xd0|src);
        assert(x86_fw_step(&s,bus)==X86_FW_OK);
        assert(s.r[2]==(wide?value:(original&0xffff0000)|(value&0xffff)) && s.flags==0x8d7 && s.ip==3);
    }
    for(unsigned sign=0;sign<2;sign++)for(unsigned word=0;word<2;word++)for(unsigned wide=0;wide<2;wide++) {
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=true;s.seg[X86_FS].base=0x100;
        s.r[2]=0x200;s.r[0]=0x12345678;s.flags=0x8d7;
        unsigned p=0;if(!wide)memory[p++]=0x66;memory[p++]=0x64;memory[p++]=0x0f;
        memory[p++]=(uint8_t)((word?0xb7:0xb6)+(sign?8:0));
        memory[p++]=0x42;memory[p++]=4;memory[0x304]=0x80;memory[0x305]=0x80;
        uint32_t expected=sign?(word?0xffff8080u:0xffffff80u):(word?0x8080:0x80);
        assert(x86_fw_step(&s,bus)==X86_FW_OK && s.ip==p && s.flags==0x8d7);
        assert(s.r[0]==(wide?expected:0x12340000|(expected&0xffff)));
        s.ip=0;s.seg[X86_FS].limit=0x203;struct x86_fw_cpu before=s;
        assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
        s.seg[X86_FS].limit=UINT32_MAX;s.r[2]=sizeof memory;before=s;
        assert(x86_fw_step(&s,bus)==X86_FW_MEMORY && !memcmp(&s,&before,sizeof s));
    }
    struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=true;
    s.r[3]=0x200;s.r[1]=3;s.flags=0x8d7;
    const uint8_t sib_code[]={0x0f,0xbe,0x44,0x8b,4};memcpy(memory,sib_code,sizeof sib_code);
    memory[0x210]=0x80;
    assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[0]==0xffffff80 && s.ip==5 && s.flags==0x8d7);
    s.ip=0;memory[0]=0x67;memory[1]=0x0f;memory[2]=0xbe;memory[3]=0;
    struct x86_fw_cpu before=s;
    assert(x86_fw_step(&s,bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
}
static void variable_shift_tests(const struct x86_fw_bus *bus) {
    for(unsigned wide=0;wide<2;wide++)for(unsigned right=0;right<2;right++)for(unsigned count=0;count<64;count++) {
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=wide;s.r[0]=0xfedc89ab;s.r[1]=count;s.flags=2;
        uint32_t expected=s.r[0];uint64_t flags;
        if(wide) {
            if(right)__asm__ volatile("shrl %%cl,%0; pushfq; popq %1":"+r"(expected),"=r"(flags):"c"(count):"cc","memory");
            else __asm__ volatile("shll %%cl,%0; pushfq; popq %1":"+r"(expected),"=r"(flags):"c"(count):"cc","memory");
        } else {
            if(right)__asm__ volatile("shrw %%cl,%w0; pushfq; popq %1":"+r"(expected),"=r"(flags):"c"(count):"cc","memory");
            else __asm__ volatile("shlw %%cl,%w0; pushfq; popq %1":"+r"(expected),"=r"(flags):"c"(count):"cc","memory");
        }
        memory[0]=0xd3;memory[1]=right?0xe8:0xe0;
        assert(x86_fw_step(&s,bus)==X86_FW_OK && s.r[0]==expected);
        unsigned n=count&31,defined=n?0xc4:0;if(n && n<(wide?32:16))defined|=1;if(n==1)defined|=0x800;
        assert((s.flags&defined)==(flags&defined));if(!n)assert(s.flags==2);
    }
    for(unsigned carry=0;carry<2;carry++) {
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.r[2]=0xffff8000;s.flags=2|carry;
        memory[0]=0x4a;assert(x86_fw_step(&s,bus)==X86_FW_OK);
        assert(s.r[2]==0xffff7fff && (s.flags&0x811)==(0x810|carry));
    }
}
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
    for(unsigned wide=0;wide<2;wide++)for(unsigned sub=0;sub<4;sub++)
    for(unsigned i=0;i<8;i++)for(unsigned j=0;j<8;j++) {
        uint32_t native=values[i],b=values[j];uint64_t flags;
        if(sub==3) {
            if(wide)__asm__ volatile("cmpl %2,%0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory");
            else __asm__ volatile("cmpw %w2,%w0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory");
        } else if(sub==2) {
            if(wide)__asm__ volatile("addl %2,%0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory");
            else __asm__ volatile("addw %w2,%w0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory");
        } else if(sub) {
            if(wide)__asm__ volatile("subl %2,%0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory");
            else __asm__ volatile("subw %w2,%w0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory");
        } else {
            if(wide)__asm__ volatile("xorl %2,%0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory");
            else __asm__ volatile("xorw %w2,%w0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory");
        }
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.r[0]=values[i];s.r[3]=b;
        const uint8_t opcodes[]={0x31,0x29,0x01,0x39};
        unsigned p=0;if(wide)memory[p++]=0x66;memory[p++]=opcodes[sub];memory[p]=0xd8;
        step(&s,bus);assert(s.r[0]==native);
        unsigned defined=sub?0x8d5:0x8c5;assert((s.flags&defined)==(flags&defined));
    }
}
static void stack_tests(struct x86_fw_bus *bus) {
    bus->write=write_memory;
    for(unsigned wide=0;wide<2;wide++)for(unsigned stack32=0;stack32<2;stack32++) {
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=wide;s.seg[X86_SS].db=stack32;
        s.r[4]=stack32?0x100:0xfeed0100;
        uint32_t old_sp=s.r[4];unsigned width=wide?4:2;
        memory[0]=0x54;memory[1]=0x5b; /* PUSH ESP/SP observes pre-decrement value. */
        step(&s,bus);assert(s.r[4]==old_sp-width);
        uint32_t stored=0;memcpy(&stored,memory+0x100-width,width);
        assert(stored==(old_sp&(wide?UINT32_MAX:0xffff)));
        step(&s,bus);assert(s.r[4]==old_sp && s.r[3]==stored);
        s.ip=0;memory[0]=0x6a;memory[1]=0xff;memory[2]=0x58;
        step(&s,bus);step(&s,bus);assert(s.r[0]==(wide?UINT32_MAX:0xffff));
        s.ip=0;s.r[4]=old_sp;memory[0]=0x68;uint32_t replacement=0x43210200;
        memcpy(memory+1,&replacement,width);memory[1+width]=0x5c;
        step(&s,bus);step(&s,bus);
        assert(s.r[4]==(wide?replacement:(old_sp&0xffff0000u)|0x200));
    }
    struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=s.seg[X86_SS].db=true;s.r[4]=0x100;
    const uint8_t call[]={0xe8,0x0b,0,0,0};memcpy(memory,call,sizeof call);memory[0x10]=0xc3;
    step(&s,bus);assert(s.ip==0x10 && s.r[4]==0xfc && memory[0xfc]==5);
    step(&s,bus);assert(s.ip==5 && s.r[4]==0x100);
    s.ip=0;memory[0x10]=0xc2;memory[0x11]=8;memory[0x12]=0;
    step(&s,bus);step(&s,bus);assert(s.ip==5 && s.r[4]==0x108);s.r[4]=0x100;
    s.ip=0;s.seg[X86_CS].limit=0xf;struct x86_fw_cpu before=s;memset(memory+0xfc,0xa5,4);
    assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    s.seg[X86_SS].limit=UINT32_MAX;s.r[4]=sizeof memory+4;s.ip=0;memory[0]=0x54;before=s;
    assert(x86_fw_step(&s,bus)==X86_FW_MEMORY && !memcmp(&s,&before,sizeof s));
    assert(memory[0xfc]==0xa5); /* Invalid call target must not push a return address. */
    s.seg[X86_CS].limit=0xffff;s.r[4]=2;before=s;
    assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=true;s.r[4]=0x12345ff;
    const uint8_t arithmetic[]={0x83,0xe4,0xf0,0x83,0xec,8,0x83,0xc4,8,0x83,0xfc,0xf0};
    memcpy(memory,arithmetic,sizeof arithmetic);
    step(&s,bus);assert(s.r[4]==0x12345f0);
    step(&s,bus);assert(s.r[4]==0x12345e8);
    step(&s,bus);assert(s.r[4]==0x12345f0);
    step(&s,bus);assert(s.r[4]==0x12345f0 && (s.flags&1));
    s.ip=0;s.r[0]=0xffff11ff;memory[0]=0x80;memory[1]=0xc4;memory[2]=1;
    step(&s,bus);assert(s.r[0]==0xffff12ff); /* AH, not low ESP. */
}
static void immediate_oracle(const struct x86_fw_bus *bus) {
    const uint32_t inputs[]={0,1,0x7f,0x80,0x7fff,0x8000,0x7fffffff,0xffffffff};
    const unsigned operations[]={0,1,4,5,6,7};
    const uint8_t immediates[]={0,1,0x7f,0x80,0xff};
    for(unsigned form=0;form<8;form++)for(unsigned o=0;o<6;o++)
    for(unsigned i=0;i<8;i++)for(unsigned j=0;j<5;j++) {
        unsigned width=(form==0 || form==5)?1:(form==1 || form==3 || form==6)?2:4;
        uint8_t opcode=form>=5?(uint8_t)((operations[o]<<3)|(width==1?4:5)):form==0?0x80:form<3?0x81:0x83;
        uint32_t native=inputs[i],b=opcode==0x83?(uint32_t)(int32_t)(int8_t)immediates[j]:immediates[j];
        uint64_t flags;
#define NATIVE(name) do { \
        if(width==1)__asm__ volatile(name "b %b2,%b0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory"); \
        else if(width==2)__asm__ volatile(name "w %w2,%w0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory"); \
        else __asm__ volatile(name "l %2,%0; pushfq; popq %1":"+r"(native),"=&r"(flags):"r"(b):"cc","memory"); \
    } while(0)
        switch(operations[o]) {
        case 0:NATIVE("add");break;case 1:NATIVE("or");break;case 4:NATIVE("and");break;
        case 5:NATIVE("sub");break;case 6:NATIVE("xor");break;default:NATIVE("cmp");break;
        }
#undef NATIVE
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.r[0]=inputs[i];unsigned p=0;
        if(width==4)memory[p++]=0x66;memory[p++]=opcode;
        if(form<5)memory[p++]=(uint8_t)(0xc0|(operations[o]<<3));
        unsigned n=(opcode==0x81 || form>=5)?width:1;for(unsigned k=0;k<n;k++)memory[p++]=(uint8_t)(b>>(k*8));
        step(&s,bus);assert(s.r[0]==native);
        unsigned defined=(operations[o]==0 || operations[o]==5 || operations[o]==7)?0x8d5:0x8c5;
        assert((s.flags&defined)==(flags&defined));
    }
}
static void memory_operand_tests(struct x86_fw_bus *bus) {
    struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=true;
    s.seg[X86_SS].base=0x1000;s.seg[X86_DS].base=0x2000;
    s.r[4]=0x100;s.r[6]=0x12345678;bus->write=write_memory;
    const uint8_t code[]={0x89,0x74,0x24,0x10,0x8b,0x7c,0x24,0x10,0x8d,0x5c,0x24,0x2c};
    memcpy(memory,code,sizeof code);step(&s,bus);
    assert(memory[0x1110]==0x78 && memory[0x1113]==0x12);
    step(&s,bus);assert(s.r[7]==0x12345678);
    step(&s,bus);assert(s.r[3]==0x12c); /* LEA excludes the segment base. */
    s.ip=0;s.r[1]=3;const uint8_t indexed[]={0x8b,0x04,0x8d,0x40,0,0,0};
    memcpy(memory,indexed,sizeof indexed);memory[0x204c]=0xa5;memory[0x204d]=memory[0x204e]=memory[0x204f]=0;
    step(&s,bus);assert(s.r[0]==0xa5); /* no base + ECX*4 + disp32 uses DS. */
    s.ip=0;memory[0]=0x8b;memory[1]=0x45;memory[2]=0xfc;s.r[5]=0x114;
    step(&s,bus);assert(s.r[0]==0x12345678); /* EBP-4 defaults to SS. */
    s.ip=0;s.seg[X86_SS].limit=0x111;struct x86_fw_cpu before=s;
    assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
}
static void flag_stack_tests(struct x86_fw_bus *bus) {
    struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=s.seg[X86_SS].db=true;
    s.r[4]=0x100;s.flags=0x210003;memory[0]=0x9c;memory[1]=0x58;
    step(&s,bus);step(&s,bus);assert(s.r[0]==0x200003 && !(s.flags&0x10000));
    /* POPFD can toggle ID, but ignores VM/VIF/VIP/RF and reserved stack bits. */
    s.ip=0;s.r[4]=0x100;s.flags=2;memory[0]=0x9d;uint32_t image=0xffdbbaff;
    memcpy(memory+0x100,&image,4);step(&s,bus);
    assert(s.flags==((image&0x247fd5)|2) && s.r[4]==0x104);
    s.ip=0;s.r[4]=0x100;s.flags=0x240002;memory[0]=0x66;memory[1]=0x9d;
    image=1;memcpy(memory+0x100,&image,2);step(&s,bus);assert(s.flags==0x240003 && s.r[4]==0x102);
    s.ip=0;s.r[4]=0x100;memory[0]=0x9d;image=0x102;memcpy(memory+0x100,&image,4);
    struct x86_fw_cpu before=s;
    assert(x86_fw_step(&s,bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    /* The original firmware's ID-bit toggle sequence, without its RET. */
    const uint8_t detection[]={0x9c,0x9c,0x58,0x89,0xc2,0x35,0,0,0x20,0,
        0x50,0x9d,0x9c,0x58,0x9d,0x31,0xd0,0xc1,0xe8,0x15,0x83,0xe0,1};
    memcpy(memory,detection,sizeof detection);s.flags=2;s.ip=0;s.r[4]=0x100;
    for(unsigned i=0;i<13;i++)step(&s,bus);
    assert(s.r[0]==1 && s.r[4]==0x100 && s.ip==sizeof detection);
}
static void branch_tests(const struct x86_fw_bus *bus) {
    for(unsigned bits=0;bits<32;bits++) {
        uint64_t flags=((bits&1)?1:0)|((bits&2)?4:0)|((bits&4)?0x40:0)|((bits&8)?0x80:0)|((bits&16)?0x800:0);
        uint8_t expected[16];
        __asm__ volatile("pushfq; popq %%rax; movq %%rax,%%rdx; andq $-2246,%%rdx; orq %0,%%rdx; pushq %%rdx; popfq;"
            "seto 0(%1); setno 1(%1); setb 2(%1); setae 3(%1); sete 4(%1); setne 5(%1); setbe 6(%1); seta 7(%1);"
            "sets 8(%1); setns 9(%1); setp 10(%1); setnp 11(%1); setl 12(%1); setge 13(%1); setle 14(%1); setg 15(%1);"
            "pushq %%rax; popfq"::"r"(flags),"r"(expected):"rax","rdx","memory","cc");
        for(unsigned condition=0;condition<16;condition++)for(unsigned form=0;form<3;form++) {
            struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.flags=(uint32_t)flags|2;s.seg[X86_CS].db=form==2;
            unsigned length;
            if(!form){memory[0]=(uint8_t)(0x70+condition);memory[1]=5;length=2;}
            else {memory[0]=0x0f;memory[1]=(uint8_t)(0x80+condition);memory[2]=5;memory[3]=memory[4]=memory[5]=0;length=form==1?4:6;}
            step(&s,bus);assert(s.ip==length+(expected[condition]?5:0) && s.flags==(flags|2));
        }
    }
    struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.flags=0x8c3;s.r[0]=0x8000;s.r[3]=0x7fff;
    memory[0]=0x85;memory[1]=0xd8;step(&s,bus);
    assert(s.r[0]==0x8000 && s.r[3]==0x7fff && (s.flags&0x8c5)==0x44);
    x86_fw_reset(&s,0);s.ip=0;s.flags|=0x40;s.seg[X86_CS].limit=3;
    memory[0]=0x74;memory[1]=5;struct x86_fw_cpu before=s;
    assert(x86_fw_step(&s,bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    s.flags&=~0x40u;step(&s,bus);assert(s.ip==2); /* Untaken out-of-range target is legal. */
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
    memory[0]=0xf3;memory[1]=0xab;memset(memory+0x100,0xa5,8);bus.write=write_memory;s.flags|=0x10000;
    step(&s,&bus);assert(s.ip==0 && s.r[1]==1 && s.r[7]==0x104 && (s.flags&0x10000));
    const uint8_t expected[]={0x78,0x56,0x34,0x12};assert(!memcmp(memory+0x100,expected,4));
    s.seg[X86_ES].limit=0x103;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    assert(memory[0x104]==0xa5);s.seg[X86_ES].limit=0xffff;
    step(&s,&bus);assert(s.ip==2 && s.r[1]==0 && s.r[7]==0x108 && !(s.flags&0x10000));
    assert(!memcmp(memory+0x104,expected,4));
    s.ip=0;s.r[1]=0;s.r[7]=0xffffffff;s.flags|=0x10000;before=s;
    step(&s,&bus);assert(s.ip==2 && s.r[7]==before.r[7] && !(s.flags&0x10000)); /* Zero count never accesses ES. */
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
    const uint8_t descriptor[]={0xff,0xff,0,0,0x34,0x9a,0xcf,0x12};memcpy(memory+0x108,descriptor,8);
    step(&s,&bus);assert(s.gdt_base==0x100 && s.gdt_limit==15);
    step(&s,&bus);assert(s.r[0]==0x60000010);
    step(&s,&bus);step(&s,&bus);assert(s.cr0==0x60000011 && !s.seg[X86_CS].db);
    before=s;memory[0x10d]&=0x7f;
    assert(x86_fw_step(&s,&bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    memory[0x10d]|=0x80;step(&s,&bus);
    assert(s.ip==0x20 && s.seg[X86_CS].base==0x12340000 && s.seg[X86_CS].db);
    assert(s.seg[X86_CS].selector==8 && s.seg[X86_CS].limit==UINT32_MAX);
    assert(memory[0x10d]==0x9b);
    /* Loading a data selector sets the descriptor's Accessed bit in guest RAM. */
    x86_fw_reset(&s,0);s.ip=0;s.cr0|=1;s.gdt_base=0x100;s.gdt_limit=23;s.r[0]=0x10;
    const uint8_t data_descriptor[]={0xff,0xff,0,0,0x78,0x92,0x40,0x56};
    memcpy(memory+0x110,data_descriptor,8);memory[0]=0x8e;memory[1]=0xd8;
    bus.write=write_memory;before=s;
    struct x86_fw_bus reject_bus=bus;reject_bus.write=reject_write;
    assert(x86_fw_step(&s,&reject_bus)==X86_FW_MEMORY && !memcmp(&s,&before,sizeof s));
    assert(memory[0x115]==0x92);
    struct x86_fw_bus read_only_bus=bus;read_only_bus.write=NULL;
    assert(x86_fw_step(&s,&read_only_bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    step(&s,&bus);assert(s.seg[X86_DS].selector==0x10 && memory[0x115]==0x93);
    /* Accessed descriptors need no write callback; real-mode loads need none either. */
    s.ip=0;read_only_bus=bus;read_only_bus.write=NULL;
    assert(x86_fw_step(&s,&read_only_bus)==X86_FW_OK);
    x86_fw_reset(&s,0);s.ip=0;s.r[0]=0x10;memory[0]=0x8e;memory[1]=0xd8;
    assert(x86_fw_step(&s,&read_only_bus)==X86_FW_OK);
    /* An invalid far-jump target must not set Accessed as a partial side effect. */
    x86_fw_reset(&s,0);s.ip=0;s.cr0|=1;s.gdt_base=0x100;s.gdt_limit=15;
    const uint8_t short_code[]={0x0f,0,0,0,0,0x9a,0,0};
    memcpy(memory+0x108,short_code,8);memory[0]=0xea;memory[1]=0x20;memory[2]=0;
    memory[3]=8;memory[4]=0;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    assert(memory[0x10d]==0x9a);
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
    x86_fw_reset(&s,0);s.ip=0;s.fp_control=0x0123;s.fp_status=0x4501;s.fp_tag=0;
    s.fp[3].significand=UINT64_C(0x123456789abcdef0);s.r[0]=0xa5a5a5a5;s.flags=0x8d7;
    memory[0]=0xdb;memory[1]=0xe3; /* FNINIT: architectural no-wait reset. */
    step(&s,&bus);
    assert(s.ip==2 && s.fp_control==0x037f && s.fp_status==0 && s.fp_tag==0xffff);
    assert(s.fp[3].significand==UINT64_C(0x123456789abcdef0));
    assert(s.r[0]==0xa5a5a5a5 && s.flags==0x8d7);
    x86_fw_reset(&s,0);s.ip=0;s.fp_control=0x0123;s.fp_status=0xffff;s.fp_tag=0x5aa5;
    s.fp[3].significand=UINT64_C(0x123456789abcdef0);memory[0]=0xdb;memory[1]=0xe2;
    step(&s,&bus);
    assert(s.ip==2 && s.fp_status==0x7f00 && s.fp_control==0x0123 && s.fp_tag==0x5aa5);
    assert(s.fp[3].significand==UINT64_C(0x123456789abcdef0));
    x86_fw_reset(&s,0);s.ip=0;memory[0]=0xdb;memory[1]=0xe1;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    for(unsigned control=4;control<=8;control*=2) {
        x86_fw_reset(&s,0);s.ip=0;s.cr0|=control;memory[0]=0xdb;memory[1]=0xe3;before=s;
        assert(x86_fw_step(&s,&bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    }
    x86_fw_reset(&s,0);s.ip=0;memory[0]=0x66;memory[1]=0x0f;memory[2]=0x6e;memory[3]=0xc0;before=s;
    /* SSE2 MOVD requires CR4.OSFXSR; fault delivery remains unimplemented. */
    assert(x86_fw_step(&s,&bus)==X86_FW_INVALID && !memcmp(&s,&before,sizeof s));
    x86_fw_reset(&s,0);s.ip=0;memory[0]=0x0f;memory[1]=0x31;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    bus.tsc=timestamp;step(&s,&bus);
    assert(s.r[0]==0x9abcdef0 && s.r[2]==0x12345678 && s.ip==2 && s.flags==2);
    x86_fw_reset(&s,0);s.ip=0;memory[0]=0x0f;memory[1]=0x20;memory[2]=0xe0;
    step(&s,&bus);assert(s.r[0]==0);
    s.ip=0;memory[1]=0x22;s.r[0]=0x200;step(&s,&bus);assert(s.cr4==0x200);
    s.ip=0;s.r[0]=0x20;before=s;
    assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
    stack_tests(&bus);
    memory_operand_tests(&bus);
    immediate_oracle(&bus);
    flag_stack_tests(&bus);
    branch_tests(&bus);
    cpuid_tests();
    extension_tests(&bus);
    variable_shift_tests(&bus);
    msr_tests();
    immediate_store_tests(&bus);
    cache_instruction_tests();
    memory_arithmetic_tests(&bus);
    bit_scan_tests(&bus);
    absolute_mov_tests(&bus);
    puts("Firmware CPU reset jump, register widths, flags, I/O and failure tests passed");
}
