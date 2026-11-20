#include "intel_idma_chain.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct fixture { uint8_t ram[256], out[32]; unsigned writes, reads;
    uint64_t fail_at, wait_at; };
static enum intel_idma_io read_mem(void *ctx, bool peripheral, uint64_t address,
                                   unsigned width, uint32_t *value) {
    struct fixture *f=ctx;
    assert(!peripheral);
    if(address==f->wait_at) return INTEL_IDMA_IO_WAIT;
    if(address==f->fail_at) return INTEL_IDMA_IO_FAULT;
    if(address<0x100000000ULL || address-0x100000000ULL>256-width)
        return INTEL_IDMA_IO_FAULT;
    unsigned off=(unsigned)(address-0x100000000ULL);
    *value=0;
    for(unsigned i=0;i<width;++i) *value|=(uint32_t)f->ram[off+i]<<(8*i);
    ++f->reads;
    return INTEL_IDMA_IO_OK;
}
static enum intel_idma_io write_fifo(void *ctx, bool peripheral, uint64_t address,
                                     unsigned width, uint32_t value) {
    struct fixture *f=ctx;
    assert(peripheral && address==0xf010 && width==1);
    if(f->writes==sizeof f->out) return INTEL_IDMA_IO_FAULT;
    f->out[f->writes++]=(uint8_t)value;
    return INTEL_IDMA_IO_OK;
}
static void word(struct fixture *f,unsigned offset,uint32_t value) {
    for(unsigned i=0;i<4;++i) f->ram[offset+i]=(uint8_t)(value>>(8*i));
}
static void descriptor(struct fixture *f,unsigned off,unsigned data,unsigned next,bool chain) {
    word(f,off,data); word(f,off+4,1); word(f,off+8,0xf010); word(f,off+12,0);
    word(f,off+16,next); word(f,off+20,next?1:0);
    word(f,off+24,0x100121u|(chain?0x18000000u:0)); word(f,off+28,4);
}
static void setup(struct fixture *f,struct intel_idma_chain *d) {
    memset(f,0,sizeof *f);
    descriptor(f,0x20,0xc0,0x48,true); descriptor(f,0x48,0xc4,0,false);
    memcpy(f->ram+0xc0,"abcdefgh",8);
    intel_idma_chain_init(d,read_mem,write_fifo,f);
    assert(intel_idma_chain_start(d,0x100000020ULL));
}
int main(void) {
    struct fixture f; struct intel_idma_chain d;
    setup(&f,&d);
    f.wait_at=0x10000002cULL;
    for(unsigned i=0;i<3;++i) assert(intel_idma_chain_step(&d)==INTEL_IDMA_CHAIN_FETCH);
    assert(intel_idma_chain_step(&d)==INTEL_IDMA_CHAIN_WAIT);
    assert(d.fetched==3 && f.writes==0);
    f.wait_at=0;
    unsigned steps=0;
    while(d.state==INTEL_IDMA_CHAIN_FETCH || d.state==INTEL_IDMA_CHAIN_TRANSFER) {
        unsigned operations=f.reads+f.writes;
        assert(++steps<100); intel_idma_chain_step(&d);
        assert(f.reads+f.writes<=operations+1);
    }
    assert(d.state==INTEL_IDMA_CHAIN_DONE && f.writes==8);
    assert(memcmp(f.out,"abcdefgh",8)==0);
    assert(intel_idma_chain_step(&d)==INTEL_IDMA_CHAIN_DONE && f.writes==8);
    setup(&f,&d); f.fail_at=0x10000002cULL;
    for(unsigned i=0;i<4;++i) intel_idma_chain_step(&d);
    assert(d.state==INTEL_IDMA_CHAIN_FAULT && f.writes==0);
    setup(&f,&d); f.fail_at=0x100000050ULL;
    for(unsigned i=0;i<60 && d.state!=INTEL_IDMA_CHAIN_FAULT;++i) intel_idma_chain_step(&d);
    assert(d.state==INTEL_IDMA_CHAIN_FAULT && f.writes==4);
    assert(memcmp(f.out,"abcd",4)==0);
    setup(&f,&d); word(&f,0x20+28,0x20004); /* DONE is not success */
    for(unsigned i=0;i<8;++i) intel_idma_chain_step(&d);
    assert(d.state==INTEL_IDMA_CHAIN_UNSUPPORTED && f.writes==0);
    setup(&f,&d); word(&f,0x20+24,0x08100121); /* partial chaining unsupported */
    for(unsigned i=0;i<8;++i) intel_idma_chain_step(&d);
    assert(d.state==INTEL_IDMA_CHAIN_UNSUPPORTED && f.writes==0);
    setup(&f,&d); word(&f,0x20+16,0); /* low 32-bit LLP zero at 4 GB */
    for(unsigned i=0;i<8;++i) intel_idma_chain_step(&d);
    assert(d.state==INTEL_IDMA_CHAIN_UNSUPPORTED && f.writes==0);
    setup(&f,&d);
    struct intel_idma_chain before=d;
    assert(!intel_idma_chain_start(&d,0x100000048ULL));
    assert(memcmp(&before,&d,sizeof d)==0);
    intel_idma_chain_reset(&d); before=d;
    assert(!intel_idma_chain_start(&d,0));
    assert(!intel_idma_chain_start(&d,0x100000000ULL));
    assert(!intel_idma_chain_start(&d,0x100000021ULL));
    assert(!intel_idma_chain_start(&d,UINT64_MAX-3));
    assert(memcmp(&before,&d,sizeof d)==0);
    /* A control-prefix crossing the mapped RAM end fails, not a short load. */
    assert(intel_idma_chain_start(&d,0x1000000e8ULL));
    for(unsigned i=0;i<8 && d.state!=INTEL_IDMA_CHAIN_FAULT;++i) intel_idma_chain_step(&d);
    assert(d.state==INTEL_IDMA_CHAIN_FAULT && f.writes==0);
    intel_idma_chain_reset(&d);
    /* Four-byte alignment is legal; do not impose the driver's eight-byte allocation. */
    descriptor(&f,0x24,0xc0,0,false);
    assert(intel_idma_chain_start(&d,0x100000024ULL));
    for(unsigned i=0;i<30 && d.state!=INTEL_IDMA_CHAIN_DONE;++i) intel_idma_chain_step(&d);
    assert(d.state==INTEL_IDMA_CHAIN_DONE);
    /* Cycles do not spin inside a step. Stop explicitly without undoing writes. */
    setup(&f,&d); word(&f,0x20+16,0x20);
    for(unsigned i=0;i<28;++i) intel_idma_chain_step(&d);
    assert(d.state==INTEL_IDMA_CHAIN_FETCH || d.state==INTEL_IDMA_CHAIN_TRANSFER);
    assert(f.writes>0);
    unsigned written=f.writes; intel_idma_chain_reset(&d);
    assert(d.state==INTEL_IDMA_CHAIN_IDLE && f.writes==written);
    puts("Intel IDMA descriptor fetch, real chained transfers and atomic rejection passed");
    return 0;
}
