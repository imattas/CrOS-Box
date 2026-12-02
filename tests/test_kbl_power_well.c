#include "kbl_power_well.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t rd(struct kbl_power_well *p,unsigned owner) {
    uint32_t v=~0u;assert(kbl_power_well_access(p,0x45400+4*owner,4,false,&v));return v;
}
static bool wr(struct kbl_power_well *p,unsigned owner,uint32_t v) {
    return kbl_power_well_access(p,0x45400+4*owner,4,true,&v);
}
int main(void) {
    const unsigned shifts[]={0,2,4,6,8,28,30};
    struct kbl_power_well p;
    for(unsigned w=0;w<7;w++) {
        kbl_power_well_init(&p);assert(rd(&p,0)==0 && rd(&p,1)==0);
        assert(kbl_power_well_fuses(&p,true,false));
        uint32_t base=0;
        if(w==KBL_PW2) {
            assert(wr(&p,0,1u<<29));assert(kbl_power_well_complete(&p,KBL_PW1,true));base=1u<<29;
            assert(kbl_power_well_fuses(&p,true,true));
        }
        uint32_t request=1u<<(shifts[w]+1),state=1u<<shifts[w];
        assert(wr(&p,0,base|request));assert(!(rd(&p,0)&state));
        assert(!wr(&p,0,base));assert(!wr(&p,1,request));
        assert(!kbl_power_well_complete(&p,w,false));
        assert(kbl_power_well_complete(&p,w,true));
        assert(rd(&p,0)&state);assert(rd(&p,1)&state);
        assert(wr(&p,1,request));assert(wr(&p,0,base));
        assert(rd(&p,0)&state);assert(!kbl_power_well_complete(&p,w,false));
        assert(kbl_power_well_external(&p,1u<<w));
        assert(wr(&p,1,0));assert(rd(&p,1)&state);
        assert(kbl_power_well_external(&p,0));
        struct kbl_power_well before=p;
        assert(kbl_power_well_flr(&p));assert(!memcmp(&p,&before,sizeof p));
        assert(!wr(&p,1,request));assert(!kbl_power_well_external(&p,1u<<w));
        assert(kbl_power_well_complete(&p,w,false));assert(!(rd(&p,0)&state));
        assert(!kbl_power_well_complete(&p,w,false));
    }
    kbl_power_well_init(&p);
    assert(!wr(&p,0,1u<<29));assert(!kbl_power_well_fuses(&p,false,true));
    assert(kbl_power_well_fuses(&p,true,false));
    assert(!wr(&p,0,(1u<<29)|(1u<<31)));assert(wr(&p,0,1u<<29));
    assert(!wr(&p,1,1u<<31));assert(kbl_power_well_complete(&p,KBL_PW1,true));
    assert(!wr(&p,1,1u<<31));assert(kbl_power_well_fuses(&p,true,true));
    assert(wr(&p,1,1u<<31));assert(!wr(&p,0,0));
    assert(kbl_power_well_complete(&p,KBL_PW2,true));assert(!wr(&p,0,0));
    assert(wr(&p,1,0));assert(!wr(&p,0,0));
    assert(kbl_power_well_complete(&p,KBL_PW2,false));assert(wr(&p,0,0));
    assert(kbl_power_well_complete(&p,KBL_PW1,false));
    assert(!p.fuse_pg1);assert(!kbl_power_well_fuses(&p,true,true));
    assert(wr(&p,0,1u<<29));assert(kbl_power_well_complete(&p,KBL_PW1,true));
    assert(!wr(&p,1,1u<<31)); /* Prior epoch's readiness cannot authorize PW2. */
    assert(kbl_power_well_fuses(&p,true,true));assert(wr(&p,1,1u<<31));
    kbl_power_well_init(&p);assert(kbl_power_well_fuses(&p,true,false));
    /* RO state writes do not grant power; read-modify-write remains valid. */
    assert(wr(&p,0,0x50000155));assert(rd(&p,0)==0);
    struct kbl_power_well before=p;
    assert(!kbl_power_well_fuses(&p,false,false));
    assert(!kbl_power_well_external(&p,128));assert(!kbl_power_well_complete(&p,7,true));
    for(unsigned bit=0;bit<32;bit++)if(!((0xf00003ffu>>bit)&1))assert(!wr(&p,0,1u<<bit));
    for(unsigned n=0;n<9;n++)if(n!=4) {
        uint32_t v=0xabcdef;
        assert(!kbl_power_well_access(&p,0x45400,n,false,&v));assert(v==0xabcdef);
    }
    uint32_t v=123;
    assert(!kbl_power_well_access(&p,0x45408,4,false,&v));assert(v==123);
    assert(!kbl_power_well_access(&p,0x45401,4,false,&v));
    assert(!kbl_power_well_access(&p,0x45400,4,false,(uint32_t *)&p));
    assert(!kbl_power_well_access(&p,0x45400,4,false,NULL));
    assert(!kbl_power_well_access(NULL,0x45400,4,false,&v));
    assert(!memcmp(&p,&before,sizeof p));
    p.state=128;assert(!kbl_power_well_flr(&p));
    assert(!kbl_power_well_access(&p,0x45400,4,false,&v));assert(v==123);
    puts("KBL power ownership, delayed state, fuse dependencies, FLR and rejection passed");
}
