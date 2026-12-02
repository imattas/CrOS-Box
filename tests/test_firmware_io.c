#include "x86_firmware.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint8_t code[8];
static unsigned calls,seen_width;static uint16_t seen_port;static uint32_t seen_value;
static bool accept;
static bool read_code(void *ctx,uint32_t address,void *bytes,size_t size) {
    (void)ctx;if(address>sizeof code || size>sizeof code-address)return false;
    memcpy(bytes,code+address,size);return true;
}
static bool out(void *ctx,uint16_t port,unsigned width,uint32_t value) {
    (void)ctx;if(!accept)return false;
    calls++;seen_port=port;seen_width=width;seen_value=value;return true;
}
static bool in(void *ctx,uint16_t port,unsigned width,uint32_t *value) {
    (void)ctx;*value=0x12345678; /* Rejected callbacks must not commit CPU state. */
    if(!accept)return false;
    calls++;seen_port=port;seen_width=width;return true;
}
int main(void) {
    for(unsigned width=1;width<=4;width*=2)for(unsigned dx=0;dx<2;dx++) {
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=true;
        s.r[0]=0xaabbccdd;s.r[2]=0xfeed0cd6;s.flags=0x8d7;
        unsigned n=0;if(width==2)code[n++]=0x66;
        code[n++]=(uint8_t)((dx?0xee:0xe6)+(width!=1));if(!dx)code[n++]=0x80;
        struct x86_fw_bus bus={.read=read_code};struct x86_fw_cpu before=s;
        assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
        bus.out=out;accept=false;calls=0;
        assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s) && !calls);
        accept=true;assert(x86_fw_step(&s,&bus)==X86_FW_OK && calls==1);
        before.ip=n;assert(!memcmp(&s,&before,sizeof s));
        assert(seen_port==(dx?0xcd6:0x80) && seen_width==width);
        assert(seen_value==(width==1?0xdd:width==2?0xccdd:0xaabbccdd));
    }
    for(unsigned width=1;width<=4;width*=2)for(unsigned dx=0;dx<2;dx++) {
        struct x86_fw_cpu s;x86_fw_reset(&s,0);s.ip=0;s.seg[X86_CS].db=true;
        s.r[0]=0xaabbccdd;s.r[2]=0xfeed0cd7;s.flags=0x8d7;
        unsigned n=0;if(width==2)code[n++]=0x66;
        code[n++]=(uint8_t)((dx?0xec:0xe4)+(width!=1));if(!dx)code[n++]=0x80;
        struct x86_fw_bus bus={.read=read_code};struct x86_fw_cpu before=s;
        assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s));
        bus.in=in;accept=false;calls=0;
        assert(x86_fw_step(&s,&bus)==X86_FW_UNSUPPORTED && !memcmp(&s,&before,sizeof s) && !calls);
        accept=true;assert(x86_fw_step(&s,&bus)==X86_FW_OK && calls==1);
        before.ip=n;before.r[0]=width==1?0xaabbcc78:width==2?0xaabb5678:0x12345678;
        assert(!memcmp(&s,&before,sizeof s));
        assert(seen_port==(dx?0xcd7:0x80) && seen_width==width);
    }
    puts("IN/OUT immediate/DX byte/word/dword routing and rejected-backend tests passed");
}
