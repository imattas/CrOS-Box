#include "intel_idma_block.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct bus { uint8_t memory[128], fifo[128]; unsigned consumed, produced;
    bool stall, fail_read, fail_write; };
static enum intel_idma_io rd(void *ctx, bool peripheral, uint64_t addr,
                              unsigned width, uint32_t *value) {
    struct bus *b = ctx;
    if (b->fail_read) return INTEL_IDMA_IO_FAULT;
    if (b->stall) return INTEL_IDMA_IO_WAIT;
    unsigned off;
    uint8_t *bytes;
    if (peripheral) {
        assert(addr == 0xf010);
        if (width > 128 - b->consumed) return INTEL_IDMA_IO_FAULT;
        off = b->consumed; b->consumed += width; bytes = b->fifo;
    } else {
        if (addr < 0x100000000ULL || addr - 0x100000000ULL > 128 - width)
            return INTEL_IDMA_IO_FAULT;
        off = (unsigned)(addr - 0x100000000ULL); bytes = b->memory;
    }
    *value = 0;
    for (unsigned i = 0; i < width; ++i) *value |= (uint32_t)bytes[off+i] << (8*i);
    return INTEL_IDMA_IO_OK;
}
static enum intel_idma_io wr(void *ctx, bool peripheral, uint64_t addr,
                              unsigned width, uint32_t value) {
    struct bus *b = ctx;
    if (b->fail_write) return INTEL_IDMA_IO_FAULT;
    if (b->stall) return INTEL_IDMA_IO_WAIT;
    unsigned off;
    uint8_t *bytes;
    if (peripheral) {
        assert(addr == 0xf010);
        if (width > 128 - b->produced) return INTEL_IDMA_IO_FAULT;
        off = b->produced; b->produced += width; bytes = b->fifo;
    } else {
        if (addr < 0x100000000ULL || addr - 0x100000000ULL > 128 - width)
            return INTEL_IDMA_IO_FAULT;
        off = (unsigned)(addr - 0x100000000ULL); bytes = b->memory;
    }
    for (unsigned i = 0; i < width; ++i) bytes[off+i] = (uint8_t)(value >> (8*i));
    return INTEL_IDMA_IO_OK;
}
static uint32_t ctl(unsigned direction, unsigned source, unsigned dest) {
    return (direction << 20) | (direction == 1 ? 1u << 8 : 1u << 10) |
           (source << 4) | (dest << 1) | 1;
}
int main(void) {
    struct intel_idma_block d;
    struct bus b;
    for (unsigned dir = 1; dir <= 2; ++dir) {
        for (unsigned src = 0; src <= 2; ++src) {
            for (unsigned dst = 0; dst <= 2; ++dst) {
                memset(&b, 0, sizeof b);
                for (unsigned i=0; i<128; ++i) {
                    b.memory[i] = dir == 1 ? (uint8_t)(i ^ 0xa5) : 0;
                    b.fifo[i] = dir == 2 ? (uint8_t)(i ^ 0xa5) : 0;
                }
                intel_idma_block_init(&d, rd, wr, &b);
                assert(intel_idma_block_start(&d, dir == 1 ? 0x100000000ULL : 0xf010,
                      dir == 1 ? 0xf010 : 0x100000000ULL, ctl(dir,src,dst), 128));
                b.stall = true;
                assert(intel_idma_block_step(&d) == INTEL_IDMA_BLOCK_WAIT);
                assert(d.read_bytes == 0 && d.written_bytes == 0);
                b.stall = false;
                unsigned steps = 0;
                while (d.state == INTEL_IDMA_BLOCK_ACTIVE && ++steps < 600)
                    intel_idma_block_step(&d);
                assert(d.state == INTEL_IDMA_BLOCK_DONE);
                assert(d.read_bytes == 128 && d.written_bytes == 128);
                assert(memcmp(b.memory, b.fifo, 128) == 0);
                unsigned consumed=b.consumed, produced=b.produced;
                assert(intel_idma_block_step(&d) == INTEL_IDMA_BLOCK_DONE);
                assert(consumed == b.consumed && produced == b.produced);
            }
        }
    }
    memset(&b, 0, sizeof b); b.memory[0]=0x12; b.memory[1]=0x34;
    intel_idma_block_init(&d, rd, wr, &b);
    assert(intel_idma_block_start(&d, 0x100000000ULL, 0xf010, ctl(1,1,0), 2));
    assert(intel_idma_block_step(&d) == INTEL_IDMA_BLOCK_ACTIVE);
    assert(d.read_bytes == 2 && d.written_bytes == 0);
    b.stall=true;
    assert(intel_idma_block_step(&d) == INTEL_IDMA_BLOCK_WAIT);
    assert(d.read_bytes == 2 && d.written_bytes == 0 && b.produced == 0);
    b.stall=false;
    assert(intel_idma_block_step(&d) == INTEL_IDMA_BLOCK_ACTIVE);
    assert(d.written_bytes == 1 && b.fifo[0] == 0x12);
    b.fail_write=true;
    assert(intel_idma_block_step(&d) == INTEL_IDMA_BLOCK_FAULT);
    assert(d.written_bytes == 1 && b.produced == 1);
    b.fail_write=false;
    assert(intel_idma_block_step(&d) == INTEL_IDMA_BLOCK_FAULT);
    intel_idma_block_reset(&d);
    assert(d.state == INTEL_IDMA_BLOCK_IDLE && b.fifo[0] == 0x12);
    assert(intel_idma_block_start(&d, 0x100000080ULL, 0xf010, ctl(1,0,0), 1));
    assert(intel_idma_block_step(&d) == INTEL_IDMA_BLOCK_FAULT);
    assert(d.read_bytes == 0 && d.written_bytes == 0);
    intel_idma_block_reset(&d);
    struct intel_idma_block before=d;
    const uint32_t bad[] = {0, 1u<<17, 1u<<18, 1u<<28, 1u<<27, 1u<<14, 1u<<11,
                           1u<<31, 7u<<4, 7u<<1, 1u<<10};
    for (unsigned i=1; i<sizeof bad/sizeof bad[0]; ++i)
        assert(!intel_idma_block_start(&d,0x100000000ULL,0xf010,ctl(1,0,0)|bad[i],4));
    assert(!intel_idma_block_start(&d,0x100000000ULL,0xf010,0,4));
    assert(!intel_idma_block_start(&d,0x100000000ULL,0xf010,ctl(1,0,0),0));
    assert(!intel_idma_block_start(&d,0x100000000ULL,0xf010,ctl(1,0,0),1u<<17));
    assert(!intel_idma_block_start(&d,0x100000001ULL,0xf010,ctl(1,2,0),4));
    assert(!intel_idma_block_start(&d,0x100000000ULL,0xf010,ctl(1,2,0),3));
    assert(!intel_idma_block_start(&d,UINT64_MAX,0xf010,ctl(1,0,0),2));
    assert(memcmp(&before,&d,sizeof d)==0);
    assert(intel_idma_block_start(&d,0x100000000ULL,0xf010,ctl(1,0,0),1));
    before=d;
    assert(!intel_idma_block_start(&d,0x100000000ULL,0xf010,ctl(1,0,0),1));
    assert(memcmp(&before,&d,sizeof d)==0);
    b.fail_read=true;
    assert(intel_idma_block_step(&d)==INTEL_IDMA_BLOCK_FAULT);
    /* Destination failure must retain already consumed peripheral bytes. */
    memset(&b,0,sizeof b);
    intel_idma_block_reset(&d);
    assert(intel_idma_block_start(&d,0xf010,0x100000080ULL,ctl(2,0,2),4));
    for (unsigned i=0;i<4;++i)
        assert(intel_idma_block_step(&d)==INTEL_IDMA_BLOCK_ACTIVE);
    assert(d.read_bytes==4 && d.written_bytes==0 && b.consumed==4);
    assert(intel_idma_block_step(&d)==INTEL_IDMA_BLOCK_FAULT);
    assert(d.buffered==4 && d.written_bytes==0 && b.consumed==4);
    intel_idma_block_reset(&d);
    assert(d.buffered==0 && b.consumed==4);
    /* Maximum byte count is accepted; backing-memory bounds remain enforced. */
    assert(intel_idma_block_start(&d,0x100000000ULL,0xf010,ctl(1,0,0),0x1ffff));
    for (unsigned i=0;i<256;++i)
        assert(intel_idma_block_step(&d)==INTEL_IDMA_BLOCK_ACTIVE);
    assert(intel_idma_block_step(&d)==INTEL_IDMA_BLOCK_FAULT);
    assert(d.read_bytes==128 && d.written_bytes==128 && b.produced==128);
    intel_idma_block_reset(&d);
    assert(!intel_idma_block_start(&d,0x100000000ULL,0xf010,ctl(1,0,0),0x20000));
    intel_idma_block_init(&d,NULL,wr,&b);
    assert(!intel_idma_block_start(&d,0x100000000ULL,0xf010,ctl(1,0,0),1));
    intel_idma_block_init(&d,rd,NULL,&b);
    assert(!intel_idma_block_start(&d,0x100000000ULL,0xf010,ctl(1,0,0),1));
    puts("Intel IDMA block byte movement, width conversion, stalls and failures passed");
    return 0;
}
