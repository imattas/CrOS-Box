#include "amd_mtrr.h"
#include <string.h>

/* AMD Family 17h Models 00h-2Fh OSRR 56255 Rev 3.03:
 * fixed MTRRs (pp. 82-116), SYS_CFG (pp. 122-123).
 * Keep routing attributes separate from the standard cache-type fields. */
#define ROUTE_MASK UINT64_C(0x1818181818181818)

void amd_mtrr_reset(struct amd_mtrr *s) { memset(s,0,sizeof *s); }

bool amd_mtrr_bank(unsigned bank,uint32_t *msr,unsigned *base,unsigned *stride) {
    if(bank>=AMD_FIXED_BANKS || !msr || !base || !stride)return false;
    if(bank==0){*msr=0x250;*base=0;*stride=0x10000;}
    else if(bank<3){*msr=0x257+bank;*base=0x80000+(bank-1)*0x20000;*stride=0x4000;}
    else {*msr=0x268+bank-3;*base=0xc0000+(bank-3)*0x8000;*stride=0x1000;}
    return true;
}
static unsigned index_of(uint32_t msr) {
    if(msr==0x250)return 0;
    if(msr==0x258 || msr==0x259)return msr-0x257;
    if(msr>=0x268 && msr<=0x26f)return msr-0x268+3;
    return AMD_FIXED_BANKS;
}
bool amd_mtrr_read(const struct amd_mtrr *s,uint32_t msr,uint64_t *value) {
    if(!value)return false;
    if(msr==0xfe){*value=0x508;return true;} /* OSRR p. 78: eight pairs, fixed, WC. */
    if(msr==0x2ff){*value=s->def_type;return true;}
    if(msr==0xc001001d){*value=s->tom2;return true;}
    if(msr>=0x200 && msr<=0x20f){*value=s->variable[msr-0x200];return true;}
    if(msr==AMD_SYSCFG){*value=s->syscfg;return true;}
    unsigned bank=index_of(msr);
    if(bank==AMD_FIXED_BANKS)return false;
    *value=s->fixed[bank];
    if(!(s->syscfg&AMD_FIXED_MODIFY))*value&=~ROUTE_MASK;
    return true;
}
bool amd_mtrr_write(struct amd_mtrr *s,uint32_t msr,uint64_t value) {
    if(msr==0xc001001d) {
        if(value&~UINT64_C(0xffffff800000))return false;
        s->tom2=value;return true;
    }
    /* OSRR pp. 80-81,119: reserved bits are error-on-write-one. */
    if(msr==0x2ff || (msr>=0x200 && msr<=0x20f)) {
        bool mask_register=msr!=0x2ff && (msr&1);
        uint64_t allowed=msr==0x2ff?UINT64_C(0xc07):
            mask_register?UINT64_C(0xfffffffff800):UINT64_C(0xfffffffff007);
        unsigned type=(unsigned)value&7;
        if((value&~allowed) || (!mask_register && (type==2 || type==3 || type==7)))return false;
        if(msr==0x2ff)s->def_type=value;else s->variable[msr-0x200]=value;
        return true;
    }
    if(msr==AMD_SYSCFG) {
        if(value&~(AMD_FIXED_ENABLE|AMD_FIXED_MODIFY|AMD_VAR_ENABLE|AMD_TOM2_ENABLE|AMD_TOM2_FORCE_WB))return false;
        s->syscfg=value;return true;
    }
    unsigned bank=index_of(msr);
    if(bank==AMD_FIXED_BANKS)return false;
    for(unsigned byte=0;byte<8;byte++) {
        unsigned v=(unsigned)(value>>(byte*8))&255,type=v&7;
        if((v&0xe0) || type==2 || type==3 || type==7)return false;
    }
    if(!(s->syscfg&AMD_FIXED_MODIFY)) {
        if(value&ROUTE_MASK)return false;
        value|=s->fixed[bank]&ROUTE_MASK;
    }
    s->fixed[bank]=value;return true;
}
static unsigned fixed_byte(const struct amd_mtrr *s,unsigned address) {
    unsigned bank,byte;
    if(address<0x80000){bank=0;byte=address/0x10000;}
    else if(address<0xc0000){bank=1+(address-0x80000)/0x20000;byte=(address%0x20000)/0x4000;}
    else {bank=3+(address-0xc0000)/0x8000;byte=(address%0x8000)/0x1000;}
    return (unsigned)(s->fixed[bank]>>(byte*8))&255;
}
bool amd_mtrr_type(const struct amd_mtrr *s,uint64_t address,unsigned *type) {
    if(!type || address>=UINT64_C(0x1000000000000))return false;
    unsigned result;
    if(!(s->def_type&0x800))result=0;
    else if(address<0x100000 && (s->def_type&0x400))result=fixed_byte(s,(unsigned)address)&7;
    else {
        unsigned seen=0;
        for(unsigned pair=0;pair<8;pair++) {
            uint64_t base=s->variable[pair*2],mask=s->variable[pair*2+1];
            if(!(mask&0x800))continue;
            mask&=UINT64_C(0xfffffffff000);
            if((address&mask)==(base&mask))seen|=1u<<(base&7);
        }
        /* APM Vol.2 rev.3.38 7.7.4: collect all matches before choosing UC; an
         * otherwise undefined pair can be covered by a third UC range. */
        if(!seen)result=(s->syscfg&AMD_TOM2_FORCE_WB) && address>=UINT64_C(0x100000000) && address<s->tom2?
            6:(unsigned)s->def_type&7;
        else if(seen&1)result=0;
        else if(seen==((1u<<4)|(1u<<6)))result=4;
        else if(!(seen&(seen-1))) {
            result=0;while(!(seen&(1u<<result)))result++;
        } else return false;
    }
    *type=result;return true;
}
unsigned amd_mtrr_route(const struct amd_mtrr *s,unsigned address) {
    if(address>=0x100000)return AMD_ROUTE_OUTSIDE;
    if(!(s->syscfg&AMD_FIXED_ENABLE))return 0;
    return fixed_byte(s,address)&(AMD_DRAM_READ|AMD_DRAM_WRITE);
}
unsigned amd_mtrr_destination(const struct amd_mtrr *s,uint64_t def_type,uint64_t top_mem,uint64_t address) {
    if(address>=UINT64_C(0x100000000))
        return (s->syscfg&AMD_TOM2_ENABLE) && address<s->tom2?AMD_DRAM_READ|AMD_DRAM_WRITE:0;
    /* APM Vol. 2 section 7.9.1: when fixed routing extensions are disabled,
     * their destination is MMIO; this is not a TOP_MEM fallback. */
    if(address<0x100000 && (def_type&0xc00)==0xc00)
        return amd_mtrr_route(s,(unsigned)address);
    return (s->syscfg&AMD_VAR_ENABLE) && address<top_mem && address<UINT64_C(0x100000000)?
           AMD_DRAM_READ|AMD_DRAM_WRITE:0;
}
