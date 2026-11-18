#include "amd_mtrr.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    struct amd_mtrr s; uint64_t value;
    amd_mtrr_reset(&s);
    assert(amd_mtrr_read(&s, AMD_SYSCFG, &value) && value==0);
    assert(amd_mtrr_write(&s, AMD_SYSCFG, AMD_FIXED_MODIFY));
    assert(amd_mtrr_write(&s, 0x250, UINT64_C(0x1e1e1e1e1e1e1e1e)));
    assert(amd_mtrr_read(&s, 0x250, &value) && value==UINT64_C(0x1e1e1e1e1e1e1e1e));
    assert(amd_mtrr_route(&s,0)==0); /* Modification does not enable routing. */
    assert(amd_mtrr_write(&s, AMD_SYSCFG, AMD_FIXED_ENABLE));
    assert(amd_mtrr_read(&s, 0x250, &value) && value==UINT64_C(0x0606060606060606));
    assert(amd_mtrr_route(&s,0)==(AMD_DRAM_READ|AMD_DRAM_WRITE));
    /* Hidden bits survive ordinary writes while modification is disabled. */
    assert(amd_mtrr_write(&s,0x250,0));
    assert(amd_mtrr_route(&s,0)==(AMD_DRAM_READ|AMD_DRAM_WRITE));
    assert(!amd_mtrr_write(&s,0x250,0x18));
    assert(amd_mtrr_write(&s,AMD_SYSCFG,AMD_FIXED_ENABLE|AMD_FIXED_MODIFY));
    assert(amd_mtrr_read(&s,0x250,&value) && value==UINT64_C(0x1818181818181818));
    /* Every byte position and each fixed-range bank must decode independently. */
    static const uint32_t msrs[]={0x250,0x258,0x259,0x268,0x269,0x26a,0x26b,0x26c,0x26d,0x26e,0x26f};
    static const unsigned bases[]={0,0x80000,0xa0000,0xc0000,0xc8000,0xd0000,0xd8000,0xe0000,0xe8000,0xf0000,0xf8000};
    for(unsigned bank=0;bank<AMD_FIXED_BANKS;bank++) {
        unsigned base, stride;uint32_t msr;
        assert(amd_mtrr_bank(bank,&msr,&base,&stride));
        assert(msr==msrs[bank] && base==bases[bank]);
        assert(stride==(bank==0?0x10000u:bank<3?0x4000u:0x1000u));
        for(unsigned b=0;b<8;b++) {
            assert(amd_mtrr_write(&s,msr,UINT64_C(0x10)<<(b*8)));
            for(unsigned j=0;j<8;j++) {
                assert(amd_mtrr_route(&s,base+j*stride)==(j==b?AMD_DRAM_READ:0));
                assert(amd_mtrr_route(&s,base+(j+1)*stride-1)==(j==b?AMD_DRAM_READ:0));
            }
            assert(amd_mtrr_write(&s,msr,UINT64_C(8)<<(b*8)));
            assert(amd_mtrr_route(&s,base+b*stride)==AMD_DRAM_WRITE);
        }
    }
    struct amd_mtrr before=s;
    assert(!amd_mtrr_write(&s,0x250,0x80));
    assert(!amd_mtrr_write(&s,0x250,2));
    assert(!amd_mtrr_write(&s,AMD_SYSCFG,UINT64_C(1)<<23)); /* SME unimplemented. */
    assert(!amd_mtrr_write(&s,0x251,0));
    for(unsigned b=0;b<8;b++) {
        assert(!amd_mtrr_write(&s,0x250,UINT64_C(3)<<(b*8)));
        assert(!amd_mtrr_write(&s,0x250,UINT64_C(7)<<(b*8)));
        assert(!amd_mtrr_write(&s,0x250,UINT64_C(0x20)<<(b*8)));
    }
    assert(!memcmp(&s,&before,sizeof s));
    assert(!amd_mtrr_read(&s,0x251,&value));
    assert(amd_mtrr_route(&s,0x100000)==AMD_ROUTE_OUTSIDE);
    amd_mtrr_reset(&s);
    assert(amd_mtrr_route(&s,0)==0);
    /* Default low DRAM routing and the two fixed-MTRR enable gates. */
    assert(amd_mtrr_write(&s,AMD_SYSCFG,AMD_VAR_ENABLE|AMD_FIXED_MODIFY|AMD_FIXED_ENABLE));
    assert(amd_mtrr_write(&s,0x250,UINT64_C(0x1010101010101010)));
    assert(amd_mtrr_destination(&s,0,0x20000000,0)==0x18);
    assert(amd_mtrr_destination(&s,0x800,0x20000000,0)==0x18);
    assert(amd_mtrr_destination(&s,0x400,0x20000000,0)==0x18);
    assert(amd_mtrr_destination(&s,0xc00,0x20000000,0)==AMD_DRAM_READ);
    assert(amd_mtrr_destination(&s,0xc00,0x20000000,0x100000)==0x18);
    assert(amd_mtrr_destination(&s,0xc00,0x20000000,0x20000000)==0);
    assert(amd_mtrr_destination(&s,0xc00,0x20000000,UINT64_C(0x100000000))==0);
    assert(amd_mtrr_write(&s,AMD_SYSCFG,AMD_VAR_ENABLE));
    /* APM 7.9.1: disabled fixed extensions direct accesses to MMIO. */
    assert(amd_mtrr_destination(&s,0xc00,0x20000000,0)==0);
    assert(amd_mtrr_destination(&s,0x800,0x20000000,0)==0x18);
    assert(amd_mtrr_write(&s,AMD_SYSCFG,0));
    assert(amd_mtrr_destination(&s,0,0x20000000,0x2030000)==0);
    amd_mtrr_reset(&s);
    assert(amd_mtrr_read(&s,0xfe,&value) && value==0x508);
    assert(!amd_mtrr_write(&s,0xfe,0x508));
    assert(amd_mtrr_read(&s,0x2ff,&value) && value==0);
    assert(amd_mtrr_write(&s,0x2ff,0xc06));
    assert(amd_mtrr_read(&s,0x2ff,&value) && value==0xc06);
    before=s;
    for(unsigned bit=0;bit<64;bit++)if(!(UINT64_C(0xc07)&(UINT64_C(1)<<bit)))
        assert(!amd_mtrr_write(&s,0x2ff,UINT64_C(1)<<bit));
    assert(!amd_mtrr_write(&s,0x2ff,2));assert(!amd_mtrr_write(&s,0x2ff,3));assert(!amd_mtrr_write(&s,0x2ff,7));
    assert(!memcmp(&s,&before,sizeof s));
    for(unsigned bank=0;bank<8;bank++) {
        uint32_t base=0x200+bank*2;
        uint64_t address=UINT64_C(0x800000000000)+(bank<<20);
        assert(amd_mtrr_read(&s,base,&value) && value==0);
        assert(amd_mtrr_read(&s,base+1,&value) && value==0);
        assert(amd_mtrr_write(&s,base,address|6));
        assert(amd_mtrr_write(&s,base+1,UINT64_C(0xffffff000800)));
        assert(amd_mtrr_read(&s,base,&value) && value==(address|6));
        assert(amd_mtrr_read(&s,base+1,&value) && value==UINT64_C(0xffffff000800));
        before=s;
        for(unsigned bit=0;bit<64;bit++) {
            uint64_t v=UINT64_C(1)<<bit;
            if(!(UINT64_C(0xfffffffff007)&v))assert(!amd_mtrr_write(&s,base,v));
            if(!(UINT64_C(0xfffffffff800)&v))assert(!amd_mtrr_write(&s,base+1,v));
        }
        assert(!amd_mtrr_write(&s,base,2));assert(!amd_mtrr_write(&s,base,3));assert(!amd_mtrr_write(&s,base,7));
        assert(!memcmp(&s,&before,sizeof s));
    }
    assert(!amd_mtrr_read(&s,0x210,&value));assert(!amd_mtrr_write(&s,0x210,0));
    puts("AMD MTRR registers, masking, routing, boundaries and rejection tests passed");
}
