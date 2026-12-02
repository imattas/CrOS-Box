#include "intel_misc_decode.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
struct code {uint64_t base;uint8_t bytes[15];size_t count,calls;};
static bool fetch(void *context,uint64_t address,uint8_t *byte) {
    struct code *c=context;c->calls++;
    if(address<c->base || address-c->base>=c->count)return false;
    *byte=c->bytes[address-c->base];return true;
}
int main(void) {
    struct intel_misc_fault f={.profile_enabled=true,.long_mode=true,.error_valid=true,
        .vector=13,.cpl=0,.rip=0xfff,.rcx=0xabcdef00000001a0ULL};
    struct code c={.base=0xfff,.bytes={0x0f,0x32},.count=2};
    struct intel_misc_instruction out={.next_rip=123,.length=77};
    assert(intel_misc_decode(&f,fetch,&c,&out)==INTEL_MISC_DECODE_READ);
    assert(out.next_rip==0x1001 && out.length==2 && c.calls==2);
    c.bytes[1]=0x30;c.calls=0;
    assert(intel_misc_decode(&f,fetch,&c,&out)==INTEL_MISC_DECODE_WRITE && c.calls==2);
    const struct intel_misc_instruction saved=out;
    for(unsigned scenario=0;scenario<6;scenario++) {
        struct intel_misc_fault other=f;c.calls=0;
        switch(scenario) {
        case 0:other.profile_enabled=false;break;
        case 1:other.cpl=3;break;
        case 2:other.vector=6;break;
        case 3:other.error_code=0x20;break;
        case 4:other.software=true;break;
        case 5:other.rcx=0xdeadbeef;break;
        }
        assert(intel_misc_decode(&other,fetch,&c,&out)==INTEL_MISC_DECODE_UNRELATED && c.calls==0);
        assert(!memcmp(&out,&saved,sizeof out));
    }
    c.bytes[0]=0x8e;c.bytes[1]=0xd8;c.calls=0;
    assert(intel_misc_decode(&f,fetch,&c,&out)==INTEL_MISC_DECODE_UNRELATED && c.calls==1);
    c.bytes[0]=0x0f;c.bytes[1]=0x01;
    assert(intel_misc_decode(&f,fetch,&c,&out)==INTEL_MISC_DECODE_UNRELATED);
    const uint8_t prefixes[]={0x26,0x2e,0x36,0x3e,0x64,0x65,0x66,0x67,0xf0,0xf2,0xf3,0x40,0x4f};
    for(unsigned i=0;i<sizeof prefixes;i++) {
        c.bytes[0]=prefixes[i];c.bytes[1]=0x0f;c.bytes[2]=0x32;c.count=3;c.calls=0;
        assert(intel_misc_decode(&f,fetch,&c,&out)==INTEL_MISC_DECODE_UNSUPPORTED && c.calls==3);
        c.bytes[1]=0x8e;
        assert(intel_misc_decode(&f,fetch,&c,&out)==INTEL_MISC_DECODE_UNRELATED);
    }
    memset(c.bytes,0x66,sizeof c.bytes);c.count=15;c.calls=0;
    assert(intel_misc_decode(&f,fetch,&c,&out)==INTEL_MISC_DECODE_UNSUPPORTED && c.calls==15);
    c.bytes[0]=0x0f;c.count=1;c.calls=0;
    assert(intel_misc_decode(&f,fetch,&c,&out)==INTEL_MISC_DECODE_FETCH_FAILED && c.calls==2);
    c.count=0;
    assert(intel_misc_decode(&f,fetch,&c,&out)==INTEL_MISC_DECODE_FETCH_FAILED);
    f.long_mode=false;c.calls=0;
    assert(intel_misc_decode(&f,fetch,&c,&out)==INTEL_MISC_DECODE_UNSUPPORTED && c.calls==0);
    f.long_mode=true;f.error_valid=false;
    assert(intel_misc_decode(&f,fetch,&c,&out)==INTEL_MISC_DECODE_INVALID);
    f.error_valid=true;f.rip=UINT64_MAX-1;c.base=f.rip;c.bytes[0]=0x0f;c.bytes[1]=0x32;c.count=2;
    assert(intel_misc_decode(&f,fetch,&c,&out)==INTEL_MISC_DECODE_UNSUPPORTED);
    assert(intel_misc_decode(NULL,fetch,&c,&out)==INTEL_MISC_DECODE_INVALID);
    assert(intel_misc_decode(&f,NULL,&c,&out)==INTEL_MISC_DECODE_INVALID);
    assert(intel_misc_decode(&f,fetch,&c,NULL)==INTEL_MISC_DECODE_INVALID);
    assert(!memcmp(&out,&saved,sizeof out));
    puts("Intel misc fault qualification, bounded decode and untouched rejection output passed");return 0;
}
