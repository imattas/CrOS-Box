#include "e1000_filter.h"
#include <string.h>
#define AV 0x80000000u
void e1000_filter_power_on(struct e1000_filter *f) {
    if(f)memset(f,0,sizeof *f); /* backing zero is not exposed while unknown */
}
void e1000_filter_reset(struct e1000_filter *f) {
    if(f)for(unsigned i=0;i<16;i++)f->rar[i][1]&=~AV;
}
static bool slot(uint32_t a,unsigned n,uint32_t base,unsigned count,unsigned *i) {
    if(n!=4 || (a&3) || a<base || (a-base)/4>=count)return false;
    *i=(a-base)/4;return true;
}
bool e1000_filter_read(const struct e1000_filter *f,uint32_t a,unsigned n,uint32_t *v) {
    unsigned i;if(!f || !v)return false;
    if(slot(a,n,0x5400,32,&i)) {
        if(!f->rar_known[i/2][i%2])return false;
        *v=f->rar[i/2][i%2];return true;
    }
    if(slot(a,n,0x5200,128,&i)) {
        if(!f->mta_known[i])return false;
        *v=f->mta[i];return true;
    }
    if(slot(a,n,0x5600,128,&i)) {
        if(!f->vfta_known[i])return false;
        *v=f->vfta[i];return true;
    }
    return false;
}
bool e1000_filter_write(struct e1000_filter *f,uint32_t a,unsigned n,uint32_t v) {
    unsigned i;if(!f)return false;
    if(slot(a,n,0x5400,32,&i)) {
        if((i&1) && ((v&0x7ffc0000u) || ((v>>16)&3)>1))return false;
        f->rar[i/2][i%2]=v;f->rar_known[i/2][i%2]=true;return true;
    }
    if(slot(a,n,0x5200,128,&i)) {f->mta[i]=v;f->mta_known[i]=true;return true;}
    if(slot(a,n,0x5600,128,&i)) {f->vfta[i]=v;f->vfta_known[i]=true;return true;}
    return false;
}
bool e1000_filter_exact(const struct e1000_filter *f,const uint8_t dst[6],
                        const uint8_t src[6],bool *match) {
    if(!f || !dst || !src || !match)return false;
    bool found=false;
    for(unsigned i=0;i<16;i++) {
        uint32_t high=f->rar[i][1];
        if(!(high&AV))continue; /* AV is known zero even before first write. */
        if(!f->rar_known[i][0] || !f->rar_known[i][1])return false;
        const uint8_t *address=(high&0x10000)?src:dst;
        uint32_t low=(uint32_t)address[0]|((uint32_t)address[1]<<8)|
            ((uint32_t)address[2]<<16)|((uint32_t)address[3]<<24);
        uint32_t upper=(uint32_t)address[4]|((uint32_t)address[5]<<8);
        if(low==f->rar[i][0] && upper==(high&0xffff))found=true;
    }
    *match=found;return true;
}
static bool lookup(const uint32_t *words,const bool *known,unsigned index,bool *match) {
    if(!match || !known[index/32])return false;
    *match=(words[index/32]&(1u<<(index%32)))!=0;return true;
}
bool e1000_filter_multicast_lookup(const struct e1000_filter *f,const uint8_t address[6],
                                  unsigned mode,bool *match) {
    static const unsigned first_bit[4]={36,35,34,32};
    if(!f || !address || mode>=4 || !match)return false;
    uint64_t mac=0;
    for(unsigned i=0;i<6;i++)mac|=(uint64_t)address[i]<<(8*i);
    unsigned index=(unsigned)((mac>>first_bit[mode])&0xfff);
    return lookup(f->mta,f->mta_known,index,match);
}
bool e1000_filter_vlan_lookup(const struct e1000_filter *f,unsigned vid,bool *match) {
    if(!f || vid>=4096)return false;
    return lookup(f->vfta,f->vfta_known,vid,match);
}
bool e1000_filter_address(const struct e1000_filter *f,
                          const struct e1000_address_control *c,
                          const uint8_t *header,size_t length,bool *match) {
    if(!f || !c || !header || !match || length<14 || c->multicast_mode>=4)
        return false;
    /* Intel 317453006EN sections 3.2.1, 13.4.22 and 13.5.1:
     * broadcast can still pass exact/MTA filtering when BAM is clear. */
    bool group=(header[0]&1)!=0,broadcast=true;
    for(unsigned i=0;i<6;i++)broadcast&=header[i]==0xff;
    if((group && c->multicast_promiscuous) ||
       (!group && c->unicast_promiscuous) || (broadcast && c->broadcast_accept)) {
        *match=true;return true;
    }
    bool exact;
    if(!e1000_filter_exact(f,header,header+6,&exact))return false;
    if(exact || !group) {*match=exact;return true;}
    return e1000_filter_multicast_lookup(f,header,c->multicast_mode,match);
}
