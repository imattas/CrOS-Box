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
    amd_mtrr_reset(&s);unsigned type=99;
    assert(amd_mtrr_type(&s,0x100000,&type) && type==0);
    assert(amd_mtrr_write(&s,0x2ff,0x806));
    assert(amd_mtrr_type(&s,0x100000,&type) && type==6);
    /* A two-MiB window, all boundaries and the top physical-address bit. */
    assert(amd_mtrr_write(&s,0x200,UINT64_C(0x800000200001)));
    assert(amd_mtrr_write(&s,0x201,UINT64_C(0xffffffe00800)));
    assert(amd_mtrr_type(&s,UINT64_C(0x8000001fffff),&type) && type==6);
    assert(amd_mtrr_type(&s,UINT64_C(0x800000200000),&type) && type==1);
    assert(amd_mtrr_type(&s,UINT64_C(0x8000003fffff),&type) && type==1);
    assert(amd_mtrr_type(&s,UINT64_C(0x800000400000),&type) && type==6);
    assert(amd_mtrr_type(&s,0x200000,&type) && type==6);
    type=99;assert(!amd_mtrr_type(&s,UINT64_C(0x1000000000000),&type) && type==99);
    assert(!amd_mtrr_type(&s,0,NULL));
    /* All ordered triples: UC wins even if earlier pairs conflict. */
    const unsigned types[]={0,1,4,5,6};
    for(unsigned a=0;a<5;a++)for(unsigned b=0;b<5;b++)for(unsigned c=0;c<5;c++) {
        amd_mtrr_reset(&s);assert(amd_mtrr_write(&s,0x2ff,0x806));
        unsigned chosen[]={types[a],types[b],types[c]};
        for(unsigned n=0;n<3;n++) {
            assert(amd_mtrr_write(&s,0x200+n*2,0x200000|chosen[n]));
            assert(amd_mtrr_write(&s,0x201+n*2,UINT64_C(0xffffffe00800)));
        }
        unsigned expected=99;
        if(!chosen[0] || !chosen[1] || !chosen[2])expected=0;
        else if(chosen[0]==chosen[1] && chosen[1]==chosen[2])expected=chosen[0];
        else if((chosen[0]==4 || chosen[0]==6) && (chosen[1]==4 || chosen[1]==6) && (chosen[2]==4 || chosen[2]==6))expected=4;
        type=99;assert(amd_mtrr_type(&s,0x200000,&type)==(expected!=99) && type==expected);
    }
    /* Every fixed range overrides variable UC; SYS_CFG routing gate is independent. */
    amd_mtrr_reset(&s);assert(amd_mtrr_write(&s,0x2ff,0xc06));
    assert(amd_mtrr_write(&s,0x200,0));assert(amd_mtrr_write(&s,0x201,0x800));
    for(unsigned bank=0;bank<AMD_FIXED_BANKS;bank++) {
        uint32_t msr;unsigned base,stride;assert(amd_mtrr_bank(bank,&msr,&base,&stride));
        uint64_t value=0;for(unsigned byte=0;byte<8;byte++)value|=(uint64_t)types[byte%5]<<(byte*8);
        assert(amd_mtrr_write(&s,msr,value));
        for(unsigned byte=0;byte<8;byte++) {
            assert(amd_mtrr_type(&s,base+byte*stride,&type) && type==types[byte%5]);
            assert(amd_mtrr_type(&s,base+(byte+1)*stride-1,&type) && type==types[byte%5]);
        }
    }
    assert(amd_mtrr_type(&s,0x100000,&type) && type==0);
    assert(amd_mtrr_write(&s,0x2ff,0x806));
    assert(amd_mtrr_type(&s,0,&type) && type==0);
    assert(amd_mtrr_write(&s,0x201,0));
    assert(amd_mtrr_type(&s,0,&type) && type==6);
    assert(amd_mtrr_write(&s,0x2ff,0x406));
    assert(amd_mtrr_type(&s,0,&type) && type==0);
    for(unsigned pair=0;pair<8;pair++) {
        amd_mtrr_reset(&s);assert(amd_mtrr_write(&s,0x2ff,0x806));
        assert(amd_mtrr_write(&s,0x200+pair*2,0x200005));
        assert(amd_mtrr_write(&s,0x201+pair*2,UINT64_C(0xffffffe00800)));
        assert(amd_mtrr_type(&s,0x200000,&type) && type==5);
        assert(amd_mtrr_write(&s,0x201+pair*2,UINT64_C(0xffffffe00000)));
        assert(amd_mtrr_type(&s,0x200000,&type) && type==6);
    }
    amd_mtrr_reset(&s);
    assert(amd_mtrr_read(&s,0xc001001d,&value) && value==0);
    assert(amd_mtrr_write(&s,0xc001001d,UINT64_C(0x180000000)));
    assert(amd_mtrr_read(&s,0xc001001d,&value) && value==UINT64_C(0x180000000));
    before=s;
    for(unsigned bit=0;bit<64;bit++)if(!(UINT64_C(0xffffff800000)&(UINT64_C(1)<<bit)))
        assert(!amd_mtrr_write(&s,0xc001001d,UINT64_C(1)<<bit));
    assert(!memcmp(&s,&before,sizeof s));
    assert(amd_mtrr_write(&s,AMD_SYSCFG,UINT64_C(1)<<21));
    assert(amd_mtrr_destination(&s,0,0x20000000,UINT64_C(0xffffffff))==0);
    assert(amd_mtrr_destination(&s,0,0x20000000,UINT64_C(0x100000000))==0x18);
    assert(amd_mtrr_destination(&s,0,0x20000000,UINT64_C(0x17fffffff))==0x18);
    assert(amd_mtrr_destination(&s,0,0x20000000,UINT64_C(0x180000000))==0);
    assert(amd_mtrr_write(&s,AMD_SYSCFG,UINT64_C(1)<<22));
    assert(amd_mtrr_destination(&s,0,0x20000000,UINT64_C(0x100000000))==0);
    assert(amd_mtrr_write(&s,0x2ff,0x800));
    assert(amd_mtrr_type(&s,UINT64_C(0x100000000),&type) && type==6);
    assert(amd_mtrr_type(&s,UINT64_C(0xffffffff),&type) && type==0);
    assert(amd_mtrr_type(&s,UINT64_C(0x180000000),&type) && type==0);
    assert(amd_mtrr_write(&s,0x200,UINT64_C(0x100000004)));
    assert(amd_mtrr_write(&s,0x201,UINT64_C(0xffffffe00800)));
    assert(amd_mtrr_type(&s,UINT64_C(0x100000000),&type) && type==4);
    assert(amd_mtrr_type(&s,UINT64_C(0x100200000),&type) && type==6);
    assert(amd_mtrr_write(&s,0x2ff,0));
    assert(amd_mtrr_type(&s,UINT64_C(0x100200000),&type) && type==0);
    assert(amd_mtrr_write(&s,0x2ff,0x800));
    assert(amd_mtrr_write(&s,AMD_SYSCFG,0x7c0000));
    for(unsigned n=0;n<2;n++) {
        assert(amd_mtrr_write(&s,0xc001001d,n?UINT64_C(0x100000000):0));
        assert(amd_mtrr_destination(&s,0xc00,0x20000000,UINT64_C(0x100000000))==0);
        assert(amd_mtrr_type(&s,UINT64_C(0x100200000),&type) && type==0);
    }
    puts("AMD MTRR registers, type precedence, TOM2 routing and rejection tests passed");
}
