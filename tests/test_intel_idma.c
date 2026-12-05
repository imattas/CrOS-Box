#include "intel_idma.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct fixture { uint8_t ram[256], output[32]; unsigned writes, reads, input; bool irq, stall; };
static enum intel_idma_io rd(void *ctx,bool peripheral,uint64_t addr,unsigned width,uint32_t *v) {
    struct fixture *f=ctx;
    if(f->stall) return INTEL_IDMA_IO_WAIT;
    if(peripheral) {
        assert(addr==0xf014 && width==1); *v=f->input++;
        ++f->reads; return INTEL_IDMA_IO_OK;
    }
    if(addr<0x100000000ULL || addr-0x100000000ULL>256-width)
        return INTEL_IDMA_IO_FAULT;
    unsigned off=(unsigned)(addr-0x100000000ULL); *v=0;
    for(unsigned i=0;i<width;++i) *v|=(uint32_t)f->ram[off+i]<<(8*i);
    ++f->reads; return INTEL_IDMA_IO_OK;
}
static enum intel_idma_io wr(void *ctx,bool peripheral,uint64_t addr,unsigned width,uint32_t v) {
    struct fixture *f=ctx;
    if(f->stall) return INTEL_IDMA_IO_WAIT;
    if(!peripheral) {
        if(addr<0x100000000ULL || addr-0x100000000ULL>256-width)
            return INTEL_IDMA_IO_FAULT;
        unsigned off=(unsigned)(addr-0x100000000ULL);
        for(unsigned i=0;i<width;++i) f->ram[off+i]=(uint8_t)(v>>(8*i));
        ++f->writes; return INTEL_IDMA_IO_OK;
    }
    assert(addr==0xf010 && width==1);
    if(f->writes==32) return INTEL_IDMA_IO_FAULT;
    f->output[f->writes++]=(uint8_t)v; return INTEL_IDMA_IO_OK;
}
static void irq(void *ctx,bool level) { ((struct fixture *)ctx)->irq=level; }
static void put(struct fixture *f,unsigned off,uint32_t v) {
    for(unsigned i=0;i<4;++i) f->ram[off+i]=(uint8_t)(v>>(8*i));
}
static void write_reg(struct intel_idma *d,unsigned off,uint32_t v) {
    assert(intel_idma_mmio_write(d,off,4,v));
}
static uint32_t read_reg(struct intel_idma *d,unsigned off) {
    uint32_t v=0xdeadbeef; assert(intel_idma_mmio_read(d,off,4,&v)); return v;
}
static void setup(struct intel_idma *d,struct fixture *f) {
    memset(f,0,sizeof *f);
    put(f,0x20,0xc0); put(f,0x24,1); put(f,0x28,0xf010);
    put(f,0x38,0x100121); put(f,0x3c,4); memcpy(f->ram+0xc0,"abcd",4);
    intel_idma_init(d,rd,wr,f,irq,f);
}
static void program(struct intel_idma *d,unsigned channel) {
    unsigned base=channel*0x58;
    write_reg(d,base+0x40,3); write_reg(d,base+0x44,1);
    write_reg(d,base,0); write_reg(d,base+4,0);
    write_reg(d,base+8,0); write_reg(d,base+12,0);
    write_reg(d,base+0x1c,0x1ffff); write_reg(d,base+0x18,0x18000000);
    write_reg(d,base+0x10,0x20); write_reg(d,base+0x14,1);
}
int main(void) {
    struct intel_idma d; struct fixture f;
    setup(&d,&f);
    assert(read_reg(&d,0x398)==0 && read_reg(&d,0x3a0)==0);
    assert(read_reg(&d,0x40)==0x203);
    write_reg(&d,0x3a0,0x101); /* documented no-op when globally disabled */
    assert(read_reg(&d,0x3a0)==0 && f.reads==0);
    program(&d,0); write_reg(&d,0x398,1);
    struct intel_idma before=d;
    assert(!intel_idma_mmio_write(&d,0x3a0,4,0x303)); /* channel 1 not configured */
    assert(memcmp(&d,&before,sizeof d)==0);
    program(&d,1); write_reg(&d,0x3a0,0x303);
    assert(read_reg(&d,0x3a0)==3 && f.reads==0);
    assert(!intel_idma_mmio_write(&d,0x40,4,2)); /* fixed alignment while active */
    assert(intel_idma_mmio_write(&d,0x398,4,0)); /* request; active work owns completion */
    assert(read_reg(&d,0x398)==1 && d.disable_pending);
    assert(!intel_idma_mmio_write(&d,0x398,4,1)); /* cannot restart while off is pending */
    for(unsigned i=0;i<32 && (read_reg(&d,0x3a0)&1);++i) intel_idma_step(&d,0);
    assert(read_reg(&d,0x3a0)==2);
    assert(!intel_idma_mmio_write(&d,0x3a0,4,0x101)); /* no new channel during drain */
    for(unsigned i=0;i<32 && (read_reg(&d,0x3a0)&2);++i) intel_idma_step(&d,1);
    assert(read_reg(&d,0x3a0)==0 && read_reg(&d,0x398)==0 && !d.disable_pending);
    setup(&d,&f); program(&d,0); program(&d,1);
    write_reg(&d,0x398,1); write_reg(&d,0x3a0,0x303);
    write_reg(&d,0x40,read_reg(&d,0x40)|0x500); /* empty suspend/drain */
    assert(intel_idma_step(&d,0)==INTEL_IDMA_CHAIN_WAIT && f.reads==0);
    write_reg(&d,0x40,3);
    for(unsigned i=0;i<8;++i) intel_idma_step(&d,0);
    assert(read_reg(&d,0x1c)==0 && read_reg(&d,0x3a0)==3);
    uint32_t sentinel=0xfeed;
    assert(!intel_idma_mmio_read(&d,0,4,&sentinel) && sentinel==0xfeed);
    intel_idma_step(&d,0); /* source read: no transfer completion yet */
    assert(read_reg(&d,0x1c)==4 && read_reg(&d,0x2c0)==0);
    assert(read_reg(&d,0x40)==3 && !f.irq && f.writes==0);
    assert(intel_idma_mmio_write(&d,0x40,4,0x103)); /* suspend retains partial word */
    assert((read_reg(&d,0x40)&0x200)==0);
    assert(intel_idma_step(&d,0)==INTEL_IDMA_CHAIN_WAIT);
    struct intel_idma suspended=d;
    assert(!intel_idma_mmio_write(&d,0x40,4,0x503)); /* drain with buffered data is unresolved */
    assert(!memcmp(&d,&suspended,sizeof d));
    assert(!intel_idma_mmio_write(&d,0x3a0,4,0x100)); /* cannot discard buffered bytes */
    assert(!memcmp(&d,&suspended,sizeof d));
    assert(!intel_idma_mmio_write(&d,0x3a0,4,0x300)); /* multi-channel stop is atomic */
    assert(!memcmp(&d,&suspended,sizeof d));
    write_reg(&d,0x40,3); /* resume without flushing the buffered byte */
    assert(read_reg(&d,0)==0xc0 && read_reg(&d,4)==1);
    f.stall=true;
    assert(intel_idma_step(&d,0)==INTEL_IDMA_CHAIN_WAIT);
    assert(read_reg(&d,0x3a0)==3 && read_reg(&d,0x2c0)==0);
    f.stall=false;
    for(unsigned i=0;i<4;++i) intel_idma_step(&d,0);
    assert(f.writes==4 && memcmp(f.output,"abcd",4)==0);
    assert(read_reg(&d,0x3a0)==2 && read_reg(&d,0x2c0)==1);
    assert(read_reg(&d,0x1c)==4 && read_reg(&d,0)==0xc0 && read_reg(&d,4)==1);
    assert(!f.irq); write_reg(&d,0x310,0x101); assert(f.irq);
    write_reg(&d,0x338,1); assert(!f.irq && read_reg(&d,0x2c0)==0);
    assert(read_reg(&d,0x2c8)==1 && read_reg(&d,0x2d0)==1 && read_reg(&d,0x2d8)==1);
    write_reg(&d,0x310,0x202);
    for(unsigned i=0;i<13;++i) intel_idma_step(&d,1);
    assert(read_reg(&d,0x3a0)==0 && read_reg(&d,0x2c0)==2 && f.irq);
    write_reg(&d,0x338,2); assert(!f.irq);
    write_reg(&d,0x398,0); assert(read_reg(&d,0x398)==0);
    before=d;
    assert(!intel_idma_mmio_write(&d,0x398,4,2));
    assert(!intel_idma_mmio_write(&d,0x3a0,4,0x404));
    assert(!intel_idma_mmio_write(&d,0x40,4,0x80));
    assert(!intel_idma_mmio_write(&d,0x44,4,2));
    assert(!intel_idma_mmio_write(&d,0x18,4,0xffffffff));
    assert(!intel_idma_mmio_write(&d,0x1c,4,0x20000));
    assert(!intel_idma_mmio_write(&d,0x398,1,1));
    assert(!intel_idma_mmio_read(&d,0x20,4,&sentinel));
    assert(memcmp(&d,&before,sizeof d)==0);
    /* A descriptor fault cannot generate a successful transfer event. */
    setup(&d,&f); program(&d,0); write_reg(&d,0x10,0xfc);
    write_reg(&d,0x398,1); write_reg(&d,0x3a0,0x101);
    assert(intel_idma_step(&d,0)==INTEL_IDMA_CHAIN_FETCH);
    assert(intel_idma_step(&d,0)==INTEL_IDMA_CHAIN_FAULT);
    assert(read_reg(&d,0x2c0)==0 && !f.irq && read_reg(&d,0x3a0)==1);
    assert(intel_idma_mmio_write(&d,0x398,4,0));
    assert(read_reg(&d,0x398)==1 && d.disable_pending && read_reg(&d,0x3a0)==1);
    intel_idma_reset(&d);
    assert(read_reg(&d,0x3a0)==0 && read_reg(&d,0x398)==0 && !f.irq);
    /* Driver stop path: suspend, observe an actually empty FIFO, then clear
     * CH_EN. Termination is not a successful transfer and makes no IRQ. */
    setup(&d,&f); program(&d,0); write_reg(&d,0x398,1); write_reg(&d,0x3a0,0x101);
    write_reg(&d,0x40,0x103);
    assert((read_reg(&d,0x40)&0x200)!=0);
    assert(intel_idma_mmio_write(&d,0x3a0,4,0x100));
    assert(read_reg(&d,0x3a0)==0 && read_reg(&d,0x2c0)==0 && !f.irq);
    assert(intel_idma_step(&d,0)==INTEL_IDMA_CHAIN_IDLE && f.reads==0 && f.writes==0);
    /* INT_EN qualifies event generation, not whether data is moved. */
    setup(&d,&f); put(&f,0x38,0x100120); program(&d,0);
    write_reg(&d,0x310,0x101); write_reg(&d,0x398,1); write_reg(&d,0x3a0,0x101);
    for(unsigned i=0;i<13;++i) intel_idma_step(&d,0);
    assert(f.writes==4 && read_reg(&d,0x3a0)==0 && !f.irq);
    for(unsigned i=0;i<5;++i) assert(read_reg(&d,0x2c0+i*8)==0);
    /* DAR observes the last DWORD-aligned bus address, not the next byte. */
    setup(&d,&f);
    put(&f,0x20,0xf014); put(&f,0x24,0); put(&f,0x28,0xc8); put(&f,0x2c,1);
    put(&f,0x38,0x200401); put(&f,0x3c,8);
    program(&d,0); write_reg(&d,0x398,1); write_reg(&d,0x3a0,0x101);
    for(unsigned i=0;i<8;++i) intel_idma_step(&d,0);
    assert(!intel_idma_mmio_read(&d,8,4,&sentinel)); /* no bus write observed yet */
    for(unsigned i=0;i<8;++i) {
        intel_idma_step(&d,0); intel_idma_step(&d,0);
        assert(f.ram[0xc8+i]==i);
        if(i<7) {
            assert(read_reg(&d,8)==((0xc8+i)&~3u));
            assert(read_reg(&d,12)==1);
            assert(read_reg(&d,0x1c)==i+1);
        }
    }
    assert(read_reg(&d,0x3a0)==0 && read_reg(&d,8)==0xc8 && read_reg(&d,0x1c)==8);
    write_reg(&d,0x310,0x101); assert(f.irq);
    intel_idma_reset(&d); assert(!f.irq);
    /* SAR also reports the last aligned bus address, even for byte accesses. */
    setup(&d,&f); memcpy(f.ram+0xc1,"ijklmnop",8);
    put(&f,0x20,0xc1); put(&f,0x38,0x100101); put(&f,0x3c,8);
    program(&d,0); write_reg(&d,0x398,1); write_reg(&d,0x3a0,0x101);
    for(unsigned i=0;i<8;++i) intel_idma_step(&d,0);
    for(unsigned i=0;i<8;++i) {
        intel_idma_step(&d,0);
        assert(read_reg(&d,0)==((0xc1+i)&~3u) && read_reg(&d,4)==1);
        intel_idma_step(&d,0);
    }
    assert(read_reg(&d,0)==0xc1 && read_reg(&d,0x3a0)==0);
    assert(memcmp(f.output,"ijklmnop",8)==0);
    puts("Intel IDMA register-driven chains, completion IRQ, masking and rejection passed");
    return 0;
}
