#include "amd_lapic.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    struct amd_lapic a;amd_lapic_init(&a,0,true);
    assert(a.bar==UINT64_C(0xfee00100) && amd_lapic_resume_ready(&a));
    uint32_t value=0xabcdef;
    assert(!amd_lapic_read(&a,0xfee00020,&value,4) && value==0xabcdef);
    assert(amd_lapic_configure(&a,0xfee00900) && !amd_lapic_resume_ready(&a));
    assert(amd_lapic_read(&a,0xfee00020,&value,4) && value==0);
    assert(amd_lapic_read(&a,0xfee000f0,&value,4) && value==0xff);
    value=0x71;assert(amd_lapic_write(&a,0xfee00080,&value,4));
    value=0;assert(amd_lapic_read(&a,0xfee00080,&value,4) && value==0x71);
    value=0xee;assert(amd_lapic_write(&a,0xfee000f0,&value,4));
    struct amd_lapic before=a;
    value=0x1ff;assert(!amd_lapic_write(&a,0xfee000f0,&value,4));
    value=0x100;assert(!amd_lapic_write(&a,0xfee00080,&value,4));
    assert(!amd_lapic_write(&a,0xfee00020,&value,4));
    assert(!amd_lapic_write(&a,0xfee00380,&value,4)); /* Timer unavailable. */
    assert(!memcmp(&a,&before,sizeof a));
    for(size_t width=0;width<=8;width++)if(width!=4) {
        value=0x55;
        assert(!amd_lapic_read(&a,0xfee00080,&value,width) && value==0x55);
        assert(!amd_lapic_write(&a,0xfee00080,&value,width));
    }
    const uint64_t bad_addresses[]={0xfee00021,0xfee00030,0xfee00100,0xfee01000,UINT64_MAX};
    for(unsigned i=0;i<sizeof bad_addresses/sizeof *bad_addresses;i++) {
        value=0x55;assert(!amd_lapic_read(&a,bad_addresses[i],&value,4) && value==0x55);
    }
    assert(!amd_lapic_read(&a,0xfee00020,NULL,4));
    assert(!amd_lapic_write(&a,0xfee00080,NULL,4));
    const uint64_t bad_bars[]={1,0xfee00d00,0xfee00b00,UINT64_C(0x1000000000900)};
    for(unsigned i=0;i<sizeof bad_bars/sizeof *bad_bars;i++)
        assert(!amd_lapic_configure(&a,bad_bars[i]) && !memcmp(&a,&before,sizeof a));
    assert(amd_lapic_configure(&a,0xfee00100) && !amd_lapic_resume_ready(&a));
    assert(amd_lapic_configure(&a,UINT64_C(0x100000800))); /* 48-bit module, non-BSP. */
    assert(!amd_lapic_contains(&a,0xfee00020));
    assert(amd_lapic_read(&a,UINT64_C(0x100000080),&value,4) && value==0x71);
    assert(amd_lapic_configure(&a,0xfee00900));
    value=0;assert(amd_lapic_write(&a,0xfee00080,&value,4));
    value=0xff;assert(amd_lapic_write(&a,0xfee000f0,&value,4));
    assert(amd_lapic_configure(&a,0xfee00100) && amd_lapic_resume_ready(&a));
    amd_lapic_init(&a,7,false);assert(a.bar==0xfee00000);
    assert(amd_lapic_configure(&a,a.bar|0x800));
    assert(amd_lapic_read(&a,0xfee00020,&value,4) && value==0x07000000);
    puts("AMD local APIC base, gated register mapping and rejection tests passed");
}
