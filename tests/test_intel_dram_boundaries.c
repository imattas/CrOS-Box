#include "intel_dram_boundaries.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint32_t read_reg(struct intel_dram_boundaries *m,unsigned offset,unsigned width){
    uint32_t v=0xdeadbeef;assert(intel_dram_config(m,offset,width,false,false,&v));return v;
}
static void write_reg(struct intel_dram_boundaries *m,unsigned offset,unsigned width,uint32_t v){
    assert(intel_dram_config(m,offset,width,true,false,&v));
}
int main(void){
    struct intel_dram_boundaries m;intel_dram_uncore_reset(&m);
    assert(read_reg(&m,0x90,4)==0xfff00000 && read_reg(&m,0x94,4)==0xf);
    assert(read_reg(&m,0xa0,4)==0xfff00000 && read_reg(&m,0xa4,4)==0x7f);
    assert(read_reg(&m,0xa8,4)==0 && read_reg(&m,0xac,4)==0);
    assert(read_reg(&m,0xb4,4)==0x100000 && read_reg(&m,0xbc,4)==0x100000);
    /* Lower boundary is exclusive; changing it must change range eligibility. */
    assert(intel_dram_boundary_contains(&m,0xfffff,1));
    assert(!intel_dram_boundary_contains(&m,0xfffff,2));
    assert(!intel_dram_boundary_contains(&m,0x100000,1));
    write_reg(&m,0xbc,4,0x80000000);
    assert(intel_dram_boundary_contains(&m,0x7fffffff,1));
    assert(!intel_dram_boundary_contains(&m,0x7fffffff,2));
    /* Program high half before low half/lock; high address range remains 64-bit. */
    write_reg(&m,0xac,4,1);write_reg(&m,0xa8,4,0x40000000);
    assert(intel_dram_boundary_contains(&m,UINT64_C(0x100000000),1));
    assert(intel_dram_boundary_contains(&m,UINT64_C(0x13fffffff),1));
    assert(!intel_dram_boundary_contains(&m,UINT64_C(0x13fffffff),2));
    assert(!intel_dram_boundary_contains(&m,0xffffffff,2));
    assert(!intel_dram_boundary_contains(&m,0,0));
    assert(!intel_dram_boundary_contains(&m,UINT64_MAX,2));
    assert(!intel_dram_boundary_contains(&m,0,SIZE_MAX));
    /* Whole-register lock covers both halves, byte writes and the lock itself. */
    write_reg(&m,0xa8,1,1);write_reg(&m,0xac,4,2);write_reg(&m,0xa8,4,0);
    assert(read_reg(&m,0xac,4)==1 && read_reg(&m,0xa8,4)==0x40000001);
    assert(!intel_dram_boundary_contains(&m,UINT64_C(0x140000000),1));
    write_reg(&m,0xbc,1,1);write_reg(&m,0xbf,1,0xc0);
    assert(read_reg(&m,0xbc,4)==0x80000001);
    /* A write setting LOCK also commits address bits from that same write. */
    write_reg(&m,0xb8,4,0x7e000001);write_reg(&m,0xb8,4,0);
    assert(read_reg(&m,0xb8,4)==0x7e000001);
    /* Reserved bits stay zero; valid byte/word writes preserve other lanes. */
    write_reg(&m,0xb0,4,0x123ffffe);assert(read_reg(&m,0xb0,4)==0x12300000);
    write_reg(&m,0xb2,2,0x4567);assert(read_reg(&m,0xb0,4)==0x45600000);
    write_reg(&m,0x94,4,0xffffffff);assert(read_reg(&m,0x94,4)==0xf);
    write_reg(&m,0xa4,4,0xffffffff);assert(read_reg(&m,0xa4,4)==0x7f);
    uint32_t v=0;assert(!intel_dram_config(&m,0xb0,4,true,true,&v));
    assert(read_reg(&m,0xb0,4)==0x45600000); /* TXT semantics not established here. */
    struct intel_dram_boundaries before=m;
    const unsigned invalid[][2]={{0x8c,4},{0xc0,4},{0xa9,4},{0xab,2},{0xb0,8},{0xb0,0}};
    for(unsigned i=0;i<sizeof invalid/sizeof invalid[0];i++)for(unsigned wr=0;wr<2;wr++){
        v=0xdeadbeef;assert(!intel_dram_config(&m,invalid[i][0],invalid[i][1],wr,false,&v));
        assert(v==0xdeadbeef && !memcmp(&m,&before,sizeof m));
    }
    intel_dram_uncore_reset(&m);
    assert(read_reg(&m,0xa8,4)==0 && read_reg(&m,0xac,4)==0);
    assert(read_reg(&m,0xb8,4)==0 && read_reg(&m,0xbc,4)==0x100000);
    write_reg(&m,0xbc,4,0x40000000);assert(read_reg(&m,0xbc,4)==0x40000000);
    const unsigned offsets[]={0x90,0x98,0xa0,0xa8,0xb0,0xb4,0xb8,0xbc};
    const uint64_t defaults[]={UINT64_C(0xffff00000),0,UINT64_C(0x7ffff00000),0,0,0x100000,0,0x100000};
    for(unsigned i=0;i<8;i++){
        intel_dram_uncore_reset(&m);
        for(unsigned j=0;j<8;j++){
            uint64_t actual=read_reg(&m,offsets[j],4);
            if(j<4)actual|=(uint64_t)read_reg(&m,offsets[j]+4,4)<<32;
            assert(actual==defaults[j]);
        }
        /* Lock just this register; neighbors must retain independent state. */
        if(i<4)write_reg(&m,offsets[i]+4,4,2);
        write_reg(&m,offsets[i],4,0x20000001);
        before=m;
        write_reg(&m,offsets[i],4,0);
        if(i<4)write_reg(&m,offsets[i]+4,4,0);
        assert(!memcmp(&m,&before,sizeof m));
        unsigned neighbor=(i+1)%8;
        write_reg(&m,offsets[neighbor],4,0x30000000);
        assert(read_reg(&m,offsets[neighbor],4)==0x30000000);
        assert(m.value[i]==before.value[i]);
        /* Known TXT-locked fields ignore writes; unestablished ones reject. */
        intel_dram_uncore_reset(&m);before=m;v=0x40000001;
        assert(intel_dram_config(&m,offsets[i],4,true,true,&v)==(i<4 || i==7));
        assert(!memcmp(&m,&before,sizeof m) && v==0x40000001);
    }
    puts("Intel DRAM boundary register masks, locks, reset and range checks passed");
}
