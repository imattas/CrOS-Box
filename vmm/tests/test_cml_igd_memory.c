#include "cml_igd_memory.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    struct cml_igd_memory m={0};uint32_t v=77;
    assert(!cml_igd_memory_read(&m,true,0x50,2,&v) && v==77);
    for(unsigned d=1;d<=2;d++)for(unsigned g=1;g<=3;g++) {
        uint32_t top=0xc0000000,base=top-d*32*1048576,table=base-(1u<<g)*1048576;
        uint16_t ggc=(uint16_t)((d<<8)|(g<<6));
        assert(cml_igd_memory_configure(&m,ggc,top,base,table,0x100000000ULL));
        for(unsigned gpu=0;gpu<2;gpu++) {
            assert(cml_igd_memory_read(&m,gpu,0x50,2,&v) && v==ggc);
            assert(cml_igd_memory_read(&m,gpu,0x51,1,&v) && v==d);
            assert(cml_igd_memory_read(&m,gpu,gpu?0x5c:0xb0,4,&v) && v==base);
            for(unsigned lane=0;lane<4;lane++) {
                assert(cml_igd_memory_read(&m,gpu,(gpu?0x5c:0xb0)+lane,1,&v));
                assert(v==((base>>(lane*8))&255));
            }
        }
        assert(cml_igd_memory_read(&m,false,0xb4,4,&v) && v==table);
        assert(cml_igd_memory_read(&m,false,0xbc,4,&v) && v==top);
        assert(!cml_igd_memory_configure(&m,ggc,top,base,table+1048576,0x100000000ULL));
        assert(m.bgsm==table && m.ggc==ggc);
        assert(!cml_igd_memory_configure(&m,ggc,top,base+1048576,table,0x100000000ULL));
        assert(!cml_igd_memory_configure(&m,ggc,top,base,table,top-1));
        assert(!cml_igd_memory_configure(&m,ggc,top|1,base,table,0x100000000ULL));
        assert(!cml_igd_memory_configure(&m,ggc,top,base|1,table,0x100000000ULL));
        assert(!cml_igd_memory_configure(&m,ggc,top,base,table|1,0x100000000ULL));
        assert(m.bgsm==table && m.bdsm==base && m.tolud==top);
    }
    for(unsigned d=0;d<256;d++)if(d!=1 && d!=2)
        assert(!cml_igd_memory_configure(&m,(uint16_t)((d<<8)|0xc0),0xc0000000,0xbc000000,0xbb800000,0x100000000ULL));
    assert(!cml_igd_memory_configure(&m,0x200,0xc0000000,0xbc000000,0xbb800000,0x100000000ULL));
    for(unsigned bit=3;bit<6;bit++)
        assert(!cml_igd_memory_configure(&m,(uint16_t)(0x2c0|(1<<bit)),0xc0000000,0xbc000000,0xbb800000,0x100000000ULL));
    assert(!cml_igd_memory_configure(&m,0x2c0,0x4000000,0,0,0x100000000ULL));
    assert(!cml_igd_memory_configure(NULL,0x2c0,0xc0000000,0xbc000000,0xbb800000,0x100000000ULL));
    for(unsigned flags=0;flags<8;flags++) {
        assert(cml_igd_memory_configure(&m,(uint16_t)(0x2c0|flags),0xc0000000,0xbc000000,0xbb800000,0x100000000ULL));
        assert(cml_igd_memory_read(&m,true,0x50,2,&v) && v==(0x2c0|flags));
    }
    const unsigned bad[]={0,0x52,0x54,0x5c,0xb8,0xbd};
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++) {
        v=77;assert(!cml_igd_memory_read(&m,false,bad[i],4,&v) && v==77);
    }
    assert(!cml_igd_memory_read(&m,true,0xb0,4,&v));
    assert(!cml_igd_memory_read(&m,true,0x50,4,&v));
    assert(!cml_igd_memory_read(&m,true,0x51,2,&v));
    assert(!cml_igd_memory_read(&m,true,0x50,0,&v));
    assert(!cml_igd_memory_read(&m,true,0x50,2,NULL));
    assert(!cml_igd_memory_read(NULL,true,0x50,2,&v));
    m.bgsm+=1048576;assert(!cml_igd_memory_read(&m,true,0x50,2,&v));
    puts("Comet Lake configured DSM/GSM geometry and consistent host/GPU views passed");
}
