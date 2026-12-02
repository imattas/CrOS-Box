#include "intel_ggc.h"
#include <assert.h>
#include <stdio.h>
static uint32_t read_reg(struct intel_ggc *g,unsigned offset,unsigned width){
    uint32_t value=0;assert(intel_ggc_config(g,offset,width,false,false,&value));return value;
}
static void write_reg(struct intel_ggc *g,unsigned offset,unsigned width,uint32_t value){
    assert(intel_ggc_config(g,offset,width,true,false,&value));
}
int main(void){
    struct intel_ggc g;intel_ggc_uncore_reset(&g);
    uint64_t dsm=0,gsm=0;
    assert(read_reg(&g,0x50,2)==0x28);
    assert(intel_ggc_sizes(&g,&dsm,&gsm) && dsm==UINT64_C(160)*1024*1024 && gsm==0);
    for(unsigned mode=0;mode<32;mode++){
        intel_ggc_uncore_reset(&g);write_reg(&g,0x50,2,(mode<<3)|2);
        dsm=123;gsm=456;
        bool ok=intel_ggc_sizes(&g,&dsm,&gsm);
        assert(ok==(mode<=17));
        if(ok)assert(dsm==(mode==17?UINT64_C(1024):mode*32)*1024*1024 && gsm==0);
        else assert(dsm==123 && gsm==456);
    }
    for(unsigned mode=0;mode<4;mode++){
        intel_ggc_uncore_reset(&g);write_reg(&g,0x51,1,mode);
        dsm=123;gsm=456;bool ok=intel_ggc_sizes(&g,&dsm,&gsm);
        assert(ok==(mode<3));
        if(ok)assert(dsm==UINT64_C(160)*1024*1024 && gsm==mode*UINT64_C(1024)*1024);
        else assert(dsm==123 && gsm==456);
    }
    /* Raw size decoding does not authorize VGA cycles or validate DEVEN. */
    intel_ggc_uncore_reset(&g);write_reg(&g,0x50,2,0);
    assert(intel_ggc_sizes(&g,&dsm,&gsm) && !dsm && !gsm);
    /* Reserved RO bits read zero; the documented RW-L reserved bit is stored,
     * but its unestablished effects cannot authorize a memory layout. */
    write_reg(&g,0x50,2,0xfffe);assert(read_reg(&g,0x50,2)==0x43fa);
    write_reg(&g,0x50,2,0x4028);dsm=123;gsm=456;
    assert(!intel_ggc_sizes(&g,&dsm,&gsm) && dsm==123 && gsm==456);
    /* Lock-setting write commits fields, then all lanes ignore writes. */
    write_reg(&g,0x50,2,0x289);write_reg(&g,0x50,1,0);write_reg(&g,0x51,1,1);
    assert(read_reg(&g,0x50,2)==0x289);
    assert(intel_ggc_sizes(&g,&dsm,&gsm) && dsm==UINT64_C(1024)*1024*1024 && gsm==2*1024*1024);
    intel_ggc_uncore_reset(&g);assert(read_reg(&g,0x50,2)==0x28);
    uint32_t value=0x289;assert(intel_ggc_config(&g,0x50,2,true,true,&value));
    assert(read_reg(&g,0x50,2)==0x28);
    value=0;assert(intel_ggc_config(&g,0x50,2,false,true,&value) && value==0x28);
    const unsigned invalid[][2]={{0x4f,1},{0x52,1},{0x51,2},{0x50,4},{0x50,0}};
    for(unsigned i=0;i<sizeof invalid/sizeof invalid[0];i++)for(unsigned wr=0;wr<2;wr++){
        value=0x12345678;assert(!intel_ggc_config(&g,invalid[i][0],invalid[i][1],wr,false,&value));
        assert(value==0x12345678 && read_reg(&g,0x50,2)==0x28);
    }
    value=256;assert(!intel_ggc_config(&g,0x50,1,true,false,&value));
    assert(read_reg(&g,0x50,2)==0x28 && value==256);
    assert(!intel_ggc_config(NULL,0x50,2,false,false,&value));
    assert(!intel_ggc_config(&g,0x50,2,false,false,NULL));
    assert(!intel_ggc_sizes(NULL,&dsm,&gsm));
    assert(!intel_ggc_sizes(&g,NULL,&gsm));assert(!intel_ggc_sizes(&g,&dsm,NULL));
    puts("Intel GGC reset, lanes, locks and reserved-memory size decoding passed");
}
