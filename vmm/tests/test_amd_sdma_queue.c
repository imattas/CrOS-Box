#include "amd_sdma_queue.h"
#include "amd_gpu_regs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct memory { uint8_t bytes[16384];unsigned reads,writes; };
static bool read_memory(void *ctx,uint64_t a,void *p,size_t n) {
    struct memory *m=ctx;m->reads++;
    if(a>=sizeof m->bytes || n>sizeof m->bytes-a)return false;
    memcpy(p,m->bytes+(size_t)a,n);return true;
}
static bool write_memory(void *ctx,uint64_t a,const void *p,size_t n) {
    struct memory *m=ctx;m->writes++;
    if(a>=sizeof m->bytes || n>sizeof m->bytes-a)return false;
    memcpy(m->bytes+(size_t)a,p,n);return true;
}
static void put32(uint8_t *p,uint32_t v) { for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i)); }
static void setup(struct amd_sdma_queue *q,struct amd_gpu_regs *r,struct memory *m) {
    memset(m,0,sizeof *m);
    struct amd_sdma d={m,read_memory,write_memory,false};
    assert(amd_sdma_queue_init(q,&d));
    assert(amd_gpu_regs_init(r,0x80000,q,amd_sdma_queue_read,amd_sdma_queue_write));
    assert(amd_gpu_regs_write(r,0x4b80,4,0x100c)); /* 256-byte ring, WB enabled */
    assert(amd_gpu_regs_write(r,0x4b84,4,0x10)); /* BASE units 256 bytes */
    assert(amd_gpu_regs_write(r,0x4ba4,4,0x3000));
    const uint32_t commands[]={2,0x2000,0,0,0xdeadbeef,0x20000,0,0};
    for(unsigned i=0;i<8;i++)put32(m->bytes+0x1000+4*i,commands[i]);
    assert(amd_gpu_regs_write(r,0x4b94,4,32));
    assert(amd_gpu_regs_write(r,0x4b80,4,0x100d));
}
int main(void) {
    struct amd_sdma_queue q;struct amd_gpu_regs regs;struct memory m;uint32_t value=99;
    setup(&q,&regs,&m);
    assert(amd_gpu_regs_read(&regs,0x4a28,4,&value) && value==1);
    assert(amd_sdma_queue_service(&q)==AMD_SDMA_OK && m.reads==0 && m.writes==0);
    assert(amd_gpu_regs_write(&regs,0x4a28,4,0));
    assert(m.reads==0 && m.writes==0); /* Register access does not fabricate work. */
    assert(amd_sdma_queue_service(&q)==AMD_SDMA_OK);
    assert(m.bytes[0x2000]==0xef && m.bytes[0x2003]==0xde && m.bytes[0x3000]==32);
    assert(amd_gpu_regs_read(&regs,0x4b8c,4,&value) && value==32);
    assert(amd_gpu_regs_read(&regs,0x4b94,4,&value) && value==32);
    assert(amd_gpu_regs_write(&regs,0x4ba8,4,1));
    assert(amd_gpu_regs_read(&regs,0x4ba8,4,&value) && value==1);
    const uint32_t live[]={2,0x2004,0,0,0x12345678,0x20000,0,0};
    for(unsigned i=0;i<8;i++)put32(m.bytes+0x1020+4*i,live[i]);
    assert(amd_gpu_regs_write(&regs,0x4b94,4,64) && m.bytes[0x2004]==0);
    assert(amd_sdma_queue_service(&q)==AMD_SDMA_OK && q.ring.rptr==64);
    assert(m.bytes[0x2004]==0x78 && m.bytes[0x3000]==64);
    struct amd_sdma_queue active_saved=q;
    assert(!amd_gpu_regs_write(&regs,0x4b80,4,0x100f)); /* active resize */
    assert(!amd_gpu_regs_write(&regs,0x4b80,4,0xd)); /* active WB policy change */
    assert(!amd_gpu_regs_write(&regs,0x4b8c,4,0));
    assert(!amd_gpu_regs_write(&regs,0x4ba4,4,0x3004));
    assert(!memcmp(&q,&active_saved,sizeof q));
    assert(!amd_gpu_regs_write(&regs,0x4b84,4,0x20)); /* active reconfiguration */
    assert(amd_gpu_regs_read(&regs,0x4b84,4,&value) && value==0x10);
    assert(!amd_gpu_regs_write(&regs,0x4a28,4,2));
    assert(!amd_gpu_regs_write(&regs,0x4b80,4,0x1100d)); /* unsupported timer */
    assert(!amd_gpu_regs_write(&regs,0x4ba8,4,2)); /* unsupported IB swap */
    assert(!amd_gpu_regs_write(&regs,0x4c54,4,1)); /* unresolved MINOR_PTR_UPDATE */
    value=99;assert(!amd_gpu_regs_read(&regs,0x4c54,4,&value) && value==99);
    assert(!amd_gpu_regs_write(&regs,0x4b94,2,0));
    /* Disabled queue also gates work; indirect transport shares register state. */
    setup(&q,&regs,&m);
    assert(amd_gpu_regs_write(&regs,0x4b80,4,0x100c));
    assert(amd_gpu_regs_write(&regs,0x4a28,4,0));
    assert(amd_sdma_queue_service(&q)==AMD_SDMA_OK && m.reads==0);
    assert(amd_gpu_regs_write(&regs,0x38,4,0x4b98));
    assert(amd_gpu_regs_write(&regs,0x3c,4,1));
    assert(amd_gpu_regs_read(&regs,0x4b98,4,&value) && value==1);
    assert(amd_gpu_regs_write(&regs,0x4b98,4,0));
    assert(amd_gpu_regs_write(&regs,0x4b80,4,0x100d));
    assert(amd_sdma_queue_service(&q)==AMD_SDMA_OK && m.bytes[0x2000]==0xef);
    /* IB enable controls actual decoding, not just readback. */
    for(unsigned enabled=0;enabled<2;enabled++) {
        setup(&q,&regs,&m);
        const uint32_t ib[]={0,0,4,0x2800,0,8,0,0};
        for(unsigned i=0;i<8;i++)put32(m.bytes+0x2800+i*4,0);
        put32(m.bytes+0x2800,2);put32(m.bytes+0x2804,0x2000);put32(m.bytes+0x2810,0xabcdef01);
        for(unsigned i=0;i<8;i++)put32(m.bytes+0x1000+i*4,ib[i]);
        assert(amd_gpu_regs_write(&regs,0x4ba8,4,enabled));
        assert(amd_gpu_regs_write(&regs,0x4a28,4,0));
        assert(amd_sdma_queue_service(&q)==(enabled?AMD_SDMA_OK:AMD_SDMA_UNSUPPORTED));
        assert(q.ring.rptr==(enabled?32:8) && m.bytes[0x2000]==(enabled?1:0));
        assert(m.reads==(enabled?2u:1u)); /* disabled IB never fetches payload */
        if(!enabled) {
            assert(amd_gpu_regs_write(&regs,0x4a28,4,1));
            assert(amd_gpu_regs_write(&regs,0x4ba8,4,1));
            assert(amd_gpu_regs_write(&regs,0x4a28,4,0));
            assert(amd_sdma_queue_service(&q)==AMD_SDMA_STOPPED);
        }
    }
    setup(&q,&regs,&m);
    assert(!amd_gpu_regs_write(&regs,0x4b88,4,0x1000000));
    assert(!amd_gpu_regs_write(&regs,0x4ba4,4,0x3001));
    assert(!amd_gpu_regs_write(&regs,0x4b8c,4,1));
    assert(!amd_gpu_regs_write(&regs,0x4b94,4,1));
    assert(!amd_gpu_regs_write(&regs,0x4b80,4,1)); /* unsupported tiny enabled ring */
    assert(amd_gpu_regs_write(&regs,0x4b88,4,0x123456));
    assert(q.ring.base==UINT64_C(0x1234560000001000));
    assert(amd_gpu_regs_read(&regs,0x4b88,4,&value) && value==0x123456);
    assert(amd_gpu_regs_write(&regs,0x4ba0,4,0x12345678));
    assert(q.ring.writeback==UINT64_C(0x1234567800003000));
    assert(amd_gpu_regs_write(&regs,0x4b90,4,1));
    assert(amd_gpu_regs_read(&regs,0x4b90,4,&value) && value==1);
    struct amd_sdma_queue saved=q;
    assert(!amd_sdma_queue_init(&q,NULL) && !memcmp(&q,&saved,sizeof q));
    puts("AMD SDMA queue register tests passed");return 0;
}
