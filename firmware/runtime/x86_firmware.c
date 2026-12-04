#include "x86_firmware.h"
#include <string.h>

struct decoder { struct x86_fw_cpu *s; const struct x86_fw_bus *bus; uint32_t next; unsigned bytes; };
static enum x86_fw_result fetch(struct decoder *d,unsigned n,uint32_t *value) {
    const struct x86_fw_segment *cs=&d->s->seg[X86_CS];
    if(d->bytes+n>15 || d->next>cs->limit || n-1>cs->limit-d->next ||
       (uint64_t)cs->base+d->next+n-1>UINT32_MAX)return X86_FW_INVALID;
    uint8_t bytes[4];
    if(!d->bus->read(d->bus->context,cs->base+d->next,bytes,n))return X86_FW_MEMORY;
    *value=0;for(unsigned i=0;i<n;i++)*value|=(uint32_t)bytes[i]<<(i*8);
    d->next+=n;d->bytes+=n;return X86_FW_OK;
}
static uint32_t mask(unsigned width) {return width==4?UINT32_MAX:width==2?0xffff:0xff;}
static int64_t signed_operand(uint32_t value,unsigned width) {
    value&=mask(width);
    return (int64_t)value-((value&(1u<<(width*8-1)))?(INT64_C(1)<<(width*8)):0);
}
static uint32_t reg(const struct x86_fw_cpu *s,unsigned r,unsigned width) {
    return width==1 && r>=4?(s->r[r-4]>>8)&255:s->r[r]&mask(width);
}
static void set_reg(struct x86_fw_cpu *s,unsigned r,unsigned width,uint32_t value) {
    if(width==1 && r>=4)s->r[r-4]=(s->r[r-4]&~0xff00u)|((value&255)<<8);
    else s->r[r]=(s->r[r]&~mask(width))|(value&mask(width));
}
static void result_flags(struct x86_fw_cpu *s,uint32_t value,unsigned width) {
    unsigned ones=0;for(unsigned i=0;i<8;i++)ones+=(value>>i)&1;
    s->flags&=~0xc4u;
    if(!(value&mask(width)))s->flags|=0x40;
    if(value&(1u<<(width*8-1)))s->flags|=0x80;
    if(!(ones&1))s->flags|=4;
}
static void logic_flags(struct x86_fw_cpu *s,uint32_t value,unsigned width) {
    s->flags&=~0x811u; /* AF is undefined for logic; choose zero. */
    result_flags(s,value,width);
}
static bool condition_true(uint32_t flags,unsigned condition) {
    bool c=(flags&1)!=0,p=(flags&4)!=0,z=(flags&0x40)!=0,s=(flags&0x80)!=0,o=(flags&0x800)!=0,result;
    switch(condition>>1) {
    case 0:result=o;break;case 1:result=c;break;case 2:result=z;break;case 3:result=c||z;break;
    case 4:result=s;break;case 5:result=p;break;case 6:result=s!=o;break;default:result=z||(s!=o);break;
    }
    return (condition&1)?!result:result;
}
static bool immediate_alu(struct x86_fw_cpu *s,unsigned operation,unsigned width,uint32_t a,uint32_t b,uint32_t *r) {
    a&=mask(width);b&=mask(width);
    if(operation==1 || operation==4 || operation==6) {
        *r=operation==1?a|b:operation==4?a&b:a^b;logic_flags(s,*r,width);return true;
    }
    if(operation!=0 && operation!=2 && operation!=3 && operation!=5 && operation!=7)return false;
    unsigned carry=(operation==2 || operation==3)?s->flags&1:0;
    bool sub=operation==3 || operation==5 || operation==7;
    *r=(sub?a-b-carry:a+b+carry)&mask(width);s->flags&=~0x811u;
    if(sub?(uint64_t)a<(uint64_t)b+carry:(uint64_t)a+b+carry>mask(width))s->flags|=1;
    if((a^b^*r)&16)s->flags|=16;
    if((sub?a^b:~(a^b))&(a^*r)&(1u<<(width*8-1)))s->flags|=0x800;
    result_flags(s,*r,width);return true;
}
static enum x86_fw_result stack_address(const struct x86_fw_cpu *s,uint32_t offset,unsigned width,uint32_t *address) {
    const struct x86_fw_segment *ss=&s->seg[X86_SS];
    if(offset>ss->limit || width-1>ss->limit-offset || (uint64_t)ss->base+offset+width-1>UINT32_MAX)return X86_FW_INVALID;
    *address=ss->base+offset;return X86_FW_OK;
}
static enum x86_fw_result push(struct x86_fw_cpu *s,const struct x86_fw_bus *bus,unsigned width,uint32_t value) {
    unsigned sw=s->seg[X86_SS].db?4:2;uint32_t offset=(reg(s,4,sw)-width)&mask(sw),address;
    enum x86_fw_result result=stack_address(s,offset,width,&address);if(result)return result;
    if(!bus->write)return X86_FW_UNSUPPORTED;
    uint8_t bytes[4];for(unsigned i=0;i<width;i++)bytes[i]=(uint8_t)(value>>(i*8));
    if(!bus->write(bus->context,address,bytes,width))return X86_FW_MEMORY;
    set_reg(s,4,sw,offset);return X86_FW_OK;
}
static enum x86_fw_result pop(struct x86_fw_cpu *s,const struct x86_fw_bus *bus,unsigned width,uint32_t *value) {
    unsigned sw=s->seg[X86_SS].db?4:2;uint32_t offset=reg(s,4,sw),address;
    enum x86_fw_result result=stack_address(s,offset,width,&address);if(result)return result;
    uint8_t bytes[4];if(!bus->read(bus->context,address,bytes,width))return X86_FW_MEMORY;
    *value=0;for(unsigned i=0;i<width;i++)*value|=(uint32_t)bytes[i]<<(i*8);
    set_reg(s,4,sw,offset+width);return X86_FW_OK;
}
static enum x86_fw_result table_operand(struct decoder *d,unsigned rm,unsigned mode,unsigned segment,uint32_t *address) {
    struct x86_fw_cpu *s=d->s;uint32_t offset;
    switch(rm) {
    case 0:offset=s->r[3]+s->r[6];break;
    case 1:offset=s->r[3]+s->r[7];break;
    case 2:offset=s->r[5]+s->r[6];break;
    case 3:offset=s->r[5]+s->r[7];break;
    case 4:offset=s->r[6];break;
    case 5:offset=s->r[7];break;
    case 6:offset=mode?s->r[5]:0;break;
    default:offset=s->r[3];break;
    }
    if(segment==6)segment=((rm==2 || rm==3 || (rm==6 && mode))?X86_SS:X86_DS);
    if(mode || rm==6) {
        uint32_t disp;unsigned n=mode==1?1:2;
        enum x86_fw_result result=fetch(d,n,&disp);if(result)return result;
        offset+=n==1?(uint32_t)(int32_t)(int8_t)disp:disp;
    }
    offset&=0xffff;
    if(offset>s->seg[segment].limit || 5>s->seg[segment].limit-offset ||
       (uint64_t)s->seg[segment].base+offset+5>UINT32_MAX)return X86_FW_INVALID;
    *address=s->seg[segment].base+offset;return X86_FW_OK;
}
static enum x86_fw_result operand32(struct decoder *d,uint32_t modrm,unsigned *segment,uint32_t *offset) {
    unsigned mode=modrm>>6,base=modrm&7;bool have_base=true;*offset=0;
    if(base==4) {
        uint32_t sib;enum x86_fw_result result=fetch(d,1,&sib);if(result)return result;
        base=sib&7;unsigned index=(sib>>3)&7;
        if(index!=4)*offset=d->s->r[index]<<(sib>>6);
    }
    if(!mode && base==5)have_base=false;
    if(have_base)*offset+=d->s->r[base];
    if(*segment==6)*segment=have_base && (base==4 || base==5)?X86_SS:X86_DS;
    if(mode || !have_base) {
        uint32_t displacement;unsigned n=mode==1?1:4;
        enum x86_fw_result result=fetch(d,n,&displacement);if(result)return result;
        *offset+=n==1?(uint32_t)(int32_t)(int8_t)displacement:displacement;
    }
    return X86_FW_OK;
}
static enum x86_fw_result memory_address(const struct x86_fw_cpu *s,unsigned segment,uint32_t offset,unsigned width,bool write,uint32_t *address) {
    const struct x86_fw_segment *seg=&s->seg[segment];
    if(write && segment==X86_CS && (s->cr0&1))return X86_FW_INVALID;
    if(offset>seg->limit || width-1>seg->limit-offset || (uint64_t)seg->base+offset+width-1>UINT32_MAX)return X86_FW_INVALID;
    *address=seg->base+offset;return X86_FW_OK;
}
struct operand { bool memory; unsigned reg,width; uint32_t address; };
static enum x86_fw_result decode_operand(struct decoder *d,uint32_t modrm,bool address32,unsigned segment,unsigned width,bool writing,struct operand *o) {
    *o=(struct operand){.memory=(modrm>>6)!=3,.reg=modrm&7,.width=width};
    if(!o->memory)return X86_FW_OK;
    if(!address32)return X86_FW_UNSUPPORTED;
    uint32_t offset;enum x86_fw_result r=operand32(d,modrm,&segment,&offset);if(r)return r;
    return memory_address(d->s,segment,offset,width,writing,&o->address);
}
static enum x86_fw_result read_operand(struct decoder *d,const struct operand *o,uint32_t *value) {
    if(!o->memory){*value=reg(d->s,o->reg,o->width);return X86_FW_OK;}
    uint8_t bytes[4];if(!d->bus->read(d->bus->context,o->address,bytes,o->width))return X86_FW_MEMORY;
    *value=0;for(unsigned i=0;i<o->width;i++)*value|=(uint32_t)bytes[i]<<(8*i);return X86_FW_OK;
}
static enum x86_fw_result write_operand(struct decoder *d,const struct operand *o,uint32_t value) {
    if(!o->memory){set_reg(d->s,o->reg,o->width,value);return X86_FW_OK;}
    if(!d->bus->write)return X86_FW_UNSUPPORTED;
    uint8_t bytes[4];for(unsigned i=0;i<o->width;i++)bytes[i]=(uint8_t)(value>>(8*i));
    return d->bus->write(d->bus->context,o->address,bytes,o->width)?X86_FW_OK:X86_FW_MEMORY;
}
static enum x86_fw_result load_segment(struct x86_fw_cpu *s,const struct x86_fw_bus *bus,unsigned index,uint16_t selector,
        uint32_t *access_address,uint8_t *access_byte) {
    if(!(s->cr0&1)) {
        *access_address=0;*access_byte=1;
        s->seg[index]=(struct x86_fw_segment){(uint32_t)selector<<4,0xffff,selector,false};return X86_FW_OK;
    }
    /* Current interpreter supports ring-zero, GDT, ordinary code/data only. */
    unsigned offset=selector&~7u;
    if((selector&7) || !offset || offset>s->gdt_limit || 7u>s->gdt_limit-offset)return X86_FW_INVALID;
    if((uint64_t)s->gdt_base+offset+7>UINT32_MAX)return X86_FW_INVALID;
    uint8_t b[8];if(!bus->read(bus->context,s->gdt_base+offset,b,8))return X86_FW_MEMORY;
    if((b[5]&0xf0)!=0x90 || (b[6]&0x20))return X86_FW_INVALID;
    if(index==X86_CS) {
        if(!(b[5]&8) || (b[5]&4))return X86_FW_INVALID;
        if(!(b[5]&2))return X86_FW_UNSUPPORTED; /* Only readable code segments for now. */
    }
    else if((b[5]&0x0e)!=2)return X86_FW_UNSUPPORTED;
    *access_address=s->gdt_base+offset+5;*access_byte=b[5];
    uint32_t base=(uint32_t)b[2]|((uint32_t)b[3]<<8)|((uint32_t)b[4]<<16)|((uint32_t)b[7]<<24);
    uint32_t limit=(uint32_t)b[0]|((uint32_t)b[1]<<8)|((uint32_t)(b[6]&15)<<16);
    if(b[6]&0x80)limit=(limit<<12)|0xfff;
    s->seg[index]=(struct x86_fw_segment){base,limit,selector,(b[6]&0x40)!=0};return X86_FW_OK;
}
static enum x86_fw_result set_segment_accessed(const struct x86_fw_bus *bus,uint32_t address,uint8_t access) {
    if(access&1)return X86_FW_OK;
    if(!bus->write)return X86_FW_UNSUPPORTED;
    access|=1;
    return bus->write(bus->context,address,&access,1)?X86_FW_OK:X86_FW_MEMORY;
}
void x86_fw_reset(struct x86_fw_cpu *s,uint32_t cs_base) {
    memset(s,0,sizeof *s);s->ip=0xfff0;s->flags=2;s->cr0=0x60000010;
    for(unsigned i=0;i<6;i++)s->seg[i].limit=0xffff;
    s->seg[X86_CS].base=cs_base;s->seg[X86_CS].selector=0xf000;s->idt_limit=0x3ff;
    s->fp_control=0x37f;s->fp_tag=0xffff;
}
enum x86_fw_result x86_fw_step(struct x86_fw_cpu *cpu,const struct x86_fw_bus *bus) {
    if(!cpu || !bus || !bus->read)return X86_FW_INVALID;
    if((cpu->cr0&0x80000000u) || (cpu->flags&0x24100u) ||
       ((cpu->cr0&1) && (cpu->seg[X86_CS].selector&3)))return X86_FW_UNSUPPORTED;
    struct x86_fw_cpu next=*cpu;struct x86_fw_cpu *s=&next;
    struct decoder d={s,bus,s->ip,0};
    unsigned width=s->seg[X86_CS].db?4:2,segment=6;bool address32=s->seg[X86_CS].db,operand_override=false,repeat=false;
    uint32_t op,value,modrm;bool instruction_complete=true;
#define GET(n,v) do {enum x86_fw_result result=fetch(&d,n,&v);if(result)return result;} while(0)
#define DO(call) do {enum x86_fw_result step_result_=(call);if(step_result_)return step_result_;} while(0)
    for(;;) {
        GET(1,op);
        if(op==0x66){width=s->seg[X86_CS].db?2:4;operand_override=true;continue;}
        if(op==0x67){address32=!s->seg[X86_CS].db;continue;}
        if(op==0xf3){repeat=true;continue;}
        if(op==0x26 || op==0x2e || op==0x36 || op==0x3e){segment=(op-0x26)/8;continue;}
        if(op==0x64 || op==0x65){segment=op-0x64+X86_FS;continue;}
        break;
    }
    if(repeat && op!=0xab && op!=0xaa)return X86_FW_UNSUPPORTED;
    if(op>=0xb0 && op<=0xbf) {
        unsigned w=op<0xb8?1:width;GET(w,value);set_reg(s,op&7,w,value);
    } else if(op>=0x50 && op<=0x57) {
        DO(push(s,bus,width,reg(s,op&7,width)));
    } else if(op>=0x58 && op<=0x5f) {
        DO(pop(s,bus,width,&value));set_reg(s,op&7,width,value);
    } else if(op>=0x40 && op<=0x4f) {
        uint32_t result,carry=s->flags&1;
        immediate_alu(s,(op&8)?5:0,width,reg(s,op&7,width),1,&result);
        set_reg(s,op&7,width,result);s->flags=(s->flags&~1u)|carry;
    } else if(op>=0x70 && op<=0x7f) {
        if(operand_override)return X86_FW_UNSUPPORTED;
        GET(1,value);
        if(condition_true(s->flags,op&15)) {
            d.next=(d.next+(uint32_t)(int32_t)(int8_t)value)&mask(s->seg[X86_CS].db?4:2);
            if(d.next>s->seg[X86_CS].limit)return X86_FW_INVALID;
        }
    } else switch(op) {
    case 0xdb: /* FNCLEX (DB E2) and FNINIT (DB E3), Intel SDM Vol. 2. */
        GET(1,modrm);
        if(modrm!=0xe2 && modrm!=0xe3)return X86_FW_UNSUPPORTED;
        /* No #NM/#MF delivery exists in this interpreter; do not execute an
         * x87 operation while CR0.EM or CR0.TS requests that exception. */
        if(s->cr0&0x0cu)return X86_FW_INVALID;
        if(modrm==0xe2) s->fp_status&=~0x80ffu; /* flags 0..7 and busy bit 15 */
        else {s->fp_control=0x037f;s->fp_status=0;s->fp_tag=0xffff;}
        break;
    case 0x9c:
        DO(push(s,bus,width,s->flags&~0x30000u));break;
    case 0x9d: {
        DO(pop(s,bus,width,&value));
        uint32_t writable=width==4?0x247fd5u:0x7fd5u;
        uint32_t flags=((s->flags&~writable)|(value&writable)|2u)&~0x10000u;
        if(flags&0x4100u)return X86_FW_UNSUPPORTED; /* TF/NT need debug/task delivery. */
        s->flags=flags;break;
    }
    case 0x68:case 0x6a:
        GET(op==0x6a?1:width,value);
        if(op==0x6a)value=(uint32_t)(int32_t)(int8_t)value;
        DO(push(s,bus,width,value));break;
    case 0x69:case 0x6b: {
        GET(1,modrm);struct operand source;
        DO(decode_operand(&d,modrm,address32,segment,width,false,&source));
        GET(op==0x6b?1:width,value);
        if(op==0x6b)value=(uint32_t)(int32_t)(int8_t)value;
        uint32_t input;DO(read_operand(&d,&source,&input));
        int64_t a=signed_operand(input,width),b=signed_operand(value,width);
        int64_t sign=INT64_C(1)<<(width*8-1);
        int64_t product=a*b; /* Signed 32x32 fits in int64_t. */
        s->flags&=~0x801u;
        if(product < -sign || product>=sign)s->flags|=0x801;
        set_reg(s,(modrm>>3)&7,width,(uint32_t)product);
        /* SF/ZF/AF/PF are undefined; retain their prior values. */
        break;
    }
    case 0xe8: {
        GET(width,value);uint32_t target=(d.next+value)&mask(width);
        if(target>s->seg[X86_CS].limit)return X86_FW_INVALID;
        DO(push(s,bus,width,d.next));d.next=target;break;
    }
    case 0xc3:case 0xc2: {
        uint32_t cleanup=0;if(op==0xc2)GET(2,cleanup);
        DO(pop(s,bus,width,&value));
        if(value>s->seg[X86_CS].limit)return X86_FW_INVALID;
        unsigned sw=s->seg[X86_SS].db?4:2;set_reg(s,4,sw,reg(s,4,sw)+cleanup);
        d.next=value;break;
    }
    case 0x80:case 0x81:case 0x83: {
        GET(1,modrm);unsigned operation=(modrm>>3)&7;
        unsigned w=op==0x80?1:width;struct operand operand;
        DO(decode_operand(&d,modrm,address32,segment,w,operation!=7,&operand));
        GET(op==0x81?w:1,value);
        if(op==0x83)value=(uint32_t)(int32_t)(int8_t)value;
        uint32_t a,result;DO(read_operand(&d,&operand,&a));
        if(!immediate_alu(s,operation,w,a,value,&result))return X86_FW_UNSUPPORTED;
        if(operation!=7)DO(write_operand(&d,&operand,result));
        break;
    }
    case 0xfe:case 0xff: {
        GET(1,modrm);unsigned operation=(modrm>>3)&7;
        if(op==0xfe && operation>=2)return X86_FW_UNSUPPORTED;
        if(operation==3 || operation==5 || operation==7)return X86_FW_UNSUPPORTED;
        unsigned w=op==0xfe?1:width;
        struct operand operand;DO(decode_operand(&d,modrm,address32,segment,w,operation<2,&operand));
        DO(read_operand(&d,&operand,&value));
        if(operation<2) {
            uint32_t result,carry=s->flags&1;immediate_alu(s,operation?5:0,w,value,1,&result);
            s->flags=(s->flags&~1u)|carry;DO(write_operand(&d,&operand,result));
        } else if(operation==6) {DO(push(s,bus,width,value));}
        else {
            if(value>s->seg[X86_CS].limit)return X86_FW_INVALID;
            if(operation==2)DO(push(s,bus,width,d.next));
            d.next=value;
        }
        break;
    }
    case 0xf6:case 0xf7: {
        GET(1,modrm);unsigned operation=(modrm>>3)&7;
        if(operation!=3 && operation!=6 && operation!=7)return X86_FW_UNSUPPORTED;
        unsigned w=op==0xf6?1:width;struct operand operand;
        DO(decode_operand(&d,modrm,address32,segment,w,operation==3,&operand));DO(read_operand(&d,&operand,&value));
        if(operation==3) {
            uint32_t result;immediate_alu(s,5,w,0,value,&result);DO(write_operand(&d,&operand,result));
        } else if(operation==6) {
            uint64_t dividend=w==1?reg(s,0,2):((uint64_t)reg(s,2,w)<<(w*8))|reg(s,0,w);
            /* #DE delivery is not implemented: stop before committing state. */
            if(!value || dividend/value>mask(w))return X86_FW_INVALID;
            uint32_t quotient=(uint32_t)(dividend/value),remainder=(uint32_t)(dividend%value);
            if(w==1)set_reg(s,0,2,(remainder<<8)|quotient);
            else {set_reg(s,0,w,quotient);set_reg(s,2,w,remainder);}
            /* All arithmetic flags are undefined for DIV; retain them. */
        } else {
            int64_t dividend=w==1?signed_operand(reg(s,0,2),2):
                signed_operand(reg(s,2,w),w)*(INT64_C(1)<<(w*8))+reg(s,0,w);
            int64_t divisor=signed_operand(value,w),sign=INT64_C(1)<<(w*8-1);
            if(!divisor || (dividend==INT64_MIN && divisor==-1))return X86_FW_INVALID;
            int64_t quotient=dividend/divisor,remainder=dividend%divisor;
            if(quotient < -sign || quotient>=sign)return X86_FW_INVALID;
            if(w==1)set_reg(s,0,2,(((uint32_t)remainder&255)<<8)|((uint32_t)quotient&255));
            else {set_reg(s,0,w,(uint32_t)quotient);set_reg(s,2,w,(uint32_t)remainder);}
        }
        break;
    }
    case 0x99: /* CWD/CDQ: sign extend AX/EAX into DX/EDX; flags unchanged. */
        set_reg(s,2,width,(reg(s,0,width)&(1u<<(width*8-1)))?mask(width):0);break;
    case 0xfa:s->flags&=~0x200u;break;
    case 0xfc:s->flags&=~0x400u;break;
    case 0x90:break;
    case 0xaa:case 0xab: {
        unsigned address_width=address32?4:2,w=op==0xaa?1:width;
        uint32_t count=reg(s,1,address_width),offset=reg(s,7,address_width);
        if(repeat && !count)break;
        if(offset>s->seg[X86_ES].limit || w-1>s->seg[X86_ES].limit-offset ||
           (uint64_t)s->seg[X86_ES].base+offset+w-1>UINT32_MAX)return X86_FW_INVALID;
        uint8_t bytes[4];for(unsigned i=0;i<w;i++)bytes[i]=(uint8_t)(s->r[0]>>(i*8));
        if(!bus->write)return X86_FW_UNSUPPORTED;
        if(!bus->write(bus->context,s->seg[X86_ES].base+offset,bytes,w))return X86_FW_MEMORY;
        set_reg(s,7,address_width,offset+((s->flags&0x400)?0u-w:w));
        if(repeat){set_reg(s,1,address_width,count-1);if(count>1){d.next=cpu->ip;instruction_complete=false;}}
        break;
    }
    case 0xe9:
        GET(width,value);d.next=(d.next+value)&mask(width);
        if(d.next>s->seg[X86_CS].limit)return X86_FW_INVALID;
        break;
    case 0xeb:
        GET(1,value);d.next=(d.next+(uint32_t)(int32_t)(int8_t)value)&mask(s->seg[X86_CS].db?4:2);
        if(d.next>s->seg[X86_CS].limit)return X86_FW_INVALID;
        break;
    case 0xe4:case 0xe5:case 0xec:case 0xed: {
        unsigned w=(op&1)?width:1;uint32_t input;
        if(op&8)value=reg(s,2,2);else {GET(1,value);}
        if(!bus->in || !bus->in(bus->context,(uint16_t)value,w,&input))return X86_FW_UNSUPPORTED;
        set_reg(s,0,w,input);break;
    }
    case 0xe6:case 0xe7:case 0xee:case 0xef: {
        unsigned w=(op&1)?width:1;
        if(op&8)value=reg(s,2,2);else {GET(1,value);}
        if(!bus->out || !bus->out(bus->context,(uint16_t)value,w,reg(s,0,w)))return X86_FW_UNSUPPORTED;
        break;
    }
    case 0x8d: {
        GET(1,modrm);if((modrm>>6)==3)return X86_FW_INVALID;
        if(!address32)return X86_FW_UNSUPPORTED;
        uint32_t offset;DO(operand32(&d,modrm,&segment,&offset));set_reg(s,(modrm>>3)&7,width,offset);break;
    }
    case 0xa0:case 0xa1:case 0xa2:case 0xa3: {
        unsigned w=(op&1)?width:1;GET(address32?4:2,value);
        struct operand operand={.memory=true,.width=w};
        DO(memory_address(s,segment==6?X86_DS:segment,value,w,(op&2)!=0,&operand.address));
        if(op&2)DO(write_operand(&d,&operand,reg(s,0,w)));
        else {DO(read_operand(&d,&operand,&value));set_reg(s,0,w,value);}
        break;
    }
    case 0xc6:case 0xc7: {
        GET(1,modrm);if(modrm&0x38)return X86_FW_UNSUPPORTED;
        unsigned w=op==0xc6?1:width;uint32_t offset=0,address;
        if((modrm>>6)!=3) {
            if(!address32)return X86_FW_UNSUPPORTED;
            DO(operand32(&d,modrm,&segment,&offset));
        }
        GET(w,value);
        if((modrm>>6)==3)set_reg(s,modrm&7,w,value);
        else {
            DO(memory_address(s,segment,offset,w,true,&address));
            uint8_t bytes[4];for(unsigned i=0;i<w;i++)bytes[i]=(uint8_t)(value>>(8*i));
            if(!bus->write)return X86_FW_UNSUPPORTED;
            if(!bus->write(bus->context,address,bytes,w))return X86_FW_MEMORY;
        }
        break;
    }
    case 0x84:case 0x85:
        GET(1,modrm);if((modrm>>6)!=3)return X86_FW_UNSUPPORTED;
        {unsigned w=op==0x84?1:width;logic_flags(s,reg(s,modrm&7,w)&reg(s,(modrm>>3)&7,w),w);}
        break;
    case 0x88:case 0x89:case 0x8a:case 0x8b:
    case 0x10:case 0x11:case 0x12:case 0x13:
    case 0x18:case 0x19:case 0x1a:case 0x1b:
    case 0x2a:case 0x2b:case 0x3a:case 0x3b:
    case 0x30:case 0x31:case 0x29:case 0x01:case 0x39:case 0x09:case 0x21: {
        GET(1,modrm);unsigned w=(op&1)?width:1,r=(modrm>>3)&7;
        bool load=(op&2)!=0,mov=op>=0x88;
        struct operand operand;DO(decode_operand(&d,modrm,address32,segment,w,!load && op!=0x39,&operand));
        if(mov) {
            if(load){DO(read_operand(&d,&operand,&value));set_reg(s,r,w,value);}
            else DO(write_operand(&d,&operand,reg(s,r,w)));
        } else {
            uint32_t a,result;DO(read_operand(&d,&operand,&a));
            unsigned operation=op>>3;
            if(!immediate_alu(s,operation,w,load?reg(s,r,w):a,load?a:reg(s,r,w),&result))return X86_FW_UNSUPPORTED;
            if(operation!=7) {
                if(load)set_reg(s,r,w,result);
                else DO(write_operand(&d,&operand,result));
            }
        }
        break;
    }
    case 0x04:case 0x05:case 0x0c:case 0x0d:case 0x24:case 0x25:
    case 0x14:case 0x15:case 0x1c:case 0x1d:
    case 0x2c:case 0x2d:case 0x34:case 0x35:case 0x3c:case 0x3d: {
        unsigned w=(op&1)?width:1,operation=op>>3;uint32_t result;
        GET(w,value);
        if(!immediate_alu(s,operation,w,reg(s,0,w),value,&result))return X86_FW_UNSUPPORTED;
        if(operation!=7)set_reg(s,0,w,result);break;
    }
    case 0xc1:case 0xd3: {
        GET(1,modrm);if(op==0xc1){GET(1,value);}else value=reg(s,1,1);
        bool right=(modrm&0xf8)==0xe8;
        if((modrm&0xf8)!=0xe0 && !right)return X86_FW_UNSUPPORTED;
        unsigned count=value&31;if(!count)break;
        uint32_t a=reg(s,modrm&7,width),r=right?a>>count:(a<<count)&mask(width);
        s->flags&=~1u;
        if(count<=width*8 && ((a>>(right?count-1:width*8-count))&1))s->flags|=1;
        if(count==1){s->flags&=~0x800u;if(right?(a>>(width*8-1))&1:((r>>(width*8-1))^(s->flags&1))&1)s->flags|=0x800;}
        result_flags(s,r,width);set_reg(s,modrm&7,width,r);break;
    }
    case 0x8c:case 0x8e:
        GET(1,modrm);if((modrm>>6)!=3 || ((modrm>>3)&7)>=6)return X86_FW_UNSUPPORTED;
        if(op==0x8c)set_reg(s,modrm&7,width,s->seg[(modrm>>3)&7].selector);
        else {
            unsigned index=(modrm>>3)&7;if(index==X86_CS)return X86_FW_INVALID;
            uint32_t access_address;uint8_t access_byte;
            DO(load_segment(s,bus,index,(uint16_t)s->r[modrm&7],&access_address,&access_byte));
            DO(set_segment_accessed(bus,access_address,access_byte));
        }
        break;
    case 0xea: {
        uint32_t selector;GET(width,value);GET(2,selector);
        uint32_t access_address;uint8_t access_byte;
        DO(load_segment(s,bus,X86_CS,(uint16_t)selector,&access_address,&access_byte));
        if(value>s->seg[X86_CS].limit)return X86_FW_INVALID;
        DO(set_segment_accessed(bus,access_address,access_byte));
        d.next=value;break;
    }
    case 0x0f:
        GET(1,op);
        if(op==0x08 || op==0x09) {
            if(!bus->cache || !bus->cache(bus->context,op==0x09))return X86_FW_UNSUPPORTED;
            break;
        }
        if(op==0x30 || op==0x32) {
            uint64_t msr_value;
            if(op==0x32) {
                if(!bus->rdmsr || !bus->rdmsr(bus->context,s->r[1],&msr_value))return X86_FW_UNSUPPORTED;
                s->r[0]=(uint32_t)msr_value;s->r[2]=(uint32_t)(msr_value>>32);
            } else {
                msr_value=((uint64_t)s->r[2]<<32)|s->r[0];
                if(!bus->wrmsr || !bus->wrmsr(bus->context,s->r[1],msr_value))return X86_FW_UNSUPPORTED;
            }
            break;
        }
        if(op==0xa2) {
            uint32_t result[4];
            if(!bus->cpuid || !bus->cpuid(bus->context,s->r[0],s->r[1],result))return X86_FW_UNSUPPORTED;
            s->r[0]=result[0];s->r[3]=result[1];s->r[1]=result[2];s->r[2]=result[3];break;
        }
        if(op>=0x80 && op<=0x8f) {
            GET(width,value);
            if(condition_true(s->flags,op&15)) {
                d.next=(d.next+value)&mask(width);
                if(d.next>s->seg[X86_CS].limit)return X86_FW_INVALID;
            }
            break;
        }
        if(op==0x31) {
            uint64_t ticks;
            if(!bus->tsc || !bus->tsc(bus->context,&ticks))return X86_FW_UNSUPPORTED;
            s->r[0]=(uint32_t)ticks;s->r[2]=(uint32_t)(ticks>>32);break;
        }
        GET(1,modrm);
        if(op>=0x90 && op<=0x9f) {
            struct operand operand;DO(decode_operand(&d,modrm,address32,segment,1,true,&operand));
            DO(write_operand(&d,&operand,condition_true(s->flags,op&15)?1:0));break;
        }
        if(op==0xae) {
            if((modrm&0xf8)==0xf0) {
                if(!bus->memory_fence || !bus->memory_fence(bus->context))return X86_FW_UNSUPPORTED;
            } else if(modrm==0xf8) {
                if(!bus->store_fence || !bus->store_fence(bus->context))return X86_FW_UNSUPPORTED;
            } else if(modrm!=0xe8 || !bus->load_fence || !bus->load_fence(bus->context))
                return X86_FW_UNSUPPORTED;
            break;
        }
        if(op==0xbc || op==0xbd) {
            struct operand operand;DO(decode_operand(&d,modrm,address32,segment,width,false,&operand));
            DO(read_operand(&d,&operand,&value));
            if(!value)s->flags|=0x40; /* Undefined destination is preserved. */
            else {
                s->flags&=~0x40u;unsigned index=0;
                if(op==0xbc){while(!(value&1)){index++;value>>=1;}}
                else {while(value>>1){index++;value>>=1;}}
                set_reg(s,(modrm>>3)&7,width,index);
            }
            break;
        }
        if(op==0xb6 || op==0xb7 || op==0xbe || op==0xbf) {
            unsigned source_width=(op&1)?2:1;
            struct operand operand;DO(decode_operand(&d,modrm,address32,segment,source_width,false,&operand));
            DO(read_operand(&d,&operand,&value));
            if((op&8) && (value&(1u<<(source_width*8-1))))value|=~mask(source_width);
            set_reg(s,(modrm>>3)&7,width,value);break;
        }
        if(op==0x6e || op==0x7e) {
            if((modrm>>6)!=3)return X86_FW_UNSUPPORTED;
            if(operand_override) {
                /* 66 0F 6E/7E: legacy SSE2 MOVD, always a 32-bit transfer.
                 * Integer SSE does not alias x87/MMX or raise pending x87 faults.
                 * #UD/#NM stop atomically; guest exception delivery is absent. */
                if((s->cr0&0xc) || !(s->cr4&0x200))return X86_FW_INVALID;
                unsigned xmm=(modrm>>3)&7,r=modrm&7;
                if(op==0x6e) {
                    s->xmm[xmm][0]=s->r[r];
                    s->xmm[xmm][1]=s->xmm[xmm][2]=s->xmm[xmm][3]=0;
                } else s->r[r]=s->xmm[xmm][0];
                break;
            }
            if(s->cr0&0xc)return X86_FW_INVALID; /* EM (#UD) or TS (#NM); no delivery yet. */
            if(s->fp_status&~s->fp_control&0x3f)return X86_FW_UNSUPPORTED;
            unsigned mm=(modrm>>3)&7,r=modrm&7;
            if(op==0x6e){s->fp[mm].significand=s->r[r];s->fp[mm].sign_exponent=0xffff;}
            else s->r[r]=(uint32_t)s->fp[mm].significand;
            s->fp_tag=0;s->fp_status&=~0x3800u;
        } else
        if(op==0x20 || op==0x22) {
            if((modrm>>6)!=3)return X86_FW_INVALID;
            unsigned cr=(modrm>>3)&7;if(cr!=0 && cr!=3 && cr!=4)return X86_FW_UNSUPPORTED;
            uint32_t *control=cr==4?&s->cr4:cr?&s->cr3:&s->cr0;
            if(op==0x20)s->r[modrm&7]=*control;
            else {
                value=s->r[modrm&7];
                if(cr==4 && (value&~0x204u))return X86_FW_UNSUPPORTED; /* OSFXSR/TSD only. */
                if(!cr) {
                    if((value&0x60000000u)==0x20000000u)return X86_FW_INVALID;
                    if((value&~0x6005003fu) || ((*control&1) && !(value&1)))return X86_FW_UNSUPPORTED;
                    value|=0x10; /* AMD CR0.ET is fixed one. */
                }
                *control=value;
            }
        } else if(op==1 && ((modrm>>3)&7)>=2 && ((modrm>>3)&7)<=3 && (modrm>>6)!=3) {
            if(address32)return X86_FW_UNSUPPORTED;
            uint32_t address;DO(table_operand(&d,modrm&7,modrm>>6,segment,&address));
            uint8_t bytes[6];if(!bus->read(bus->context,address,bytes,6))return X86_FW_MEMORY;
            uint16_t limit=(uint16_t)(bytes[0]|((unsigned)bytes[1]<<8));
            uint32_t base=(uint32_t)bytes[2]|((uint32_t)bytes[3]<<8)|((uint32_t)bytes[4]<<16);
            if(width==4)base|=(uint32_t)bytes[5]<<24;
            if(((modrm>>3)&7)==2){s->gdt_base=base;s->gdt_limit=limit;}
            else {s->idt_base=base;s->idt_limit=limit;}
        } else return X86_FW_UNSUPPORTED;
        break;
    default:return X86_FW_UNSUPPORTED;
    }
    s->ip=d.next;s->flags|=2;if(instruction_complete)s->flags&=~0x10000u;
    *cpu=*s;return X86_FW_OK;
#undef GET
#undef DO
}
