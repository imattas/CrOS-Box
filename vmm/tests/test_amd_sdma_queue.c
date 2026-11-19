#include "amd_sdma_queue.h"
#include "amd_gpu_regs.h"
#include "amd_gpu_apertures.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
struct doorbell_route { struct amd_sdma_queue *queue;const struct amd_gpu_nbio *nbio; };
static bool doorbell_write(void *ctx,uint64_t offset,const void *data,size_t bytes) {
    struct doorbell_route *route=ctx;
    return amd_sdma_queue_doorbell(route->queue,
        amd_gpu_nbio_routes_sdma0(route->nbio,offset,bytes),offset,data,bytes);
}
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
    /* BAR2 routes a real 64-bit submission only after PCI and owner gates. */
    setup(&q,&regs,&m);
    assert(amd_gpu_regs_write(&regs,0x4b94,4,0));
    assert(amd_gpu_regs_write(&regs,0x4c2c,4,0x200));
    assert(amd_gpu_regs_write(&regs,0x4bc8,4,0x10000000));
    assert(amd_gpu_regs_read(&regs,0x4bc8,4,&value) && value==0x10000000);
    size_t ram_bytes=1024*1024;uint8_t *ram=calloc(1,ram_bytes);assert(ram);
    struct pci_memory_bar bars[3];
    assert(pci_memory_bar_init(&bars[0],ram_bytes,0xc0000000,true,true));
    assert(pci_memory_bar_init(&bars[1],8192,0xd0000000,true,true));
    assert(pci_memory_bar_init(&bars[2],0x80000,0xd1000000,false,false));
    struct amd_gpu_apertures apertures;
    assert(amd_gpu_apertures_init(&apertures,ram,ram_bytes,0,0,bars));
    uint8_t bell[8]={32,0,0,0,0,0,0,0};
    assert(!amd_gpu_apertures_write(&apertures,true,0xd0000200,bell,8));
    struct doorbell_route route={&q,&apertures.nbio};
    apertures.doorbell_context=&route;apertures.doorbell_write=doorbell_write;
    struct amd_sdma_queue before_bell=q;
    assert(!amd_gpu_apertures_write(&apertures,true,0xd0000200,bell,8));
    assert(amd_gpu_nbio_init_doorbells(&apertures.nbio,0,0));
    uint32_t routing=1;
    assert(amd_gpu_apertures_write(&apertures,true,0xd1003780,&routing,4));
    assert(!amd_gpu_apertures_write(&apertures,true,0xd0000200,bell,8)); /* SIZE=0 */
    routing=0x00040200;
    assert(amd_gpu_apertures_write(&apertures,true,0xd1003bc0,&routing,4));
    assert(!amd_gpu_apertures_write(&apertures,false,0xd0000200,bell,8));
    assert(!amd_gpu_apertures_write(&apertures,true,0xd0000200,bell,4));
    assert(!amd_gpu_apertures_write(&apertures,true,0xd0000208,bell,8));
    assert(!amd_gpu_apertures_write(&apertures,true,0xd0001ffc,bell,8));
    bell[0]=1;assert(!amd_gpu_apertures_write(&apertures,true,0xd0000200,bell,8));bell[0]=32;
    assert(!memcmp(&q,&before_bell,sizeof q));
    assert(amd_gpu_regs_write(&regs,0x4bc8,4,0));
    assert(!amd_gpu_apertures_write(&apertures,true,0xd0000200,bell,8));
    assert(amd_gpu_regs_write(&regs,0x4bc8,4,0x10000000));
    assert(amd_gpu_apertures_write(&apertures,true,0xd0000200,bell,8));
    assert(q.ring.wptr==32 && q.ring.rptr==0 && m.writes==0);
    assert(amd_sdma_queue_service(&q)==AMD_SDMA_OK && m.writes==0); /* still halted */
    value=99;assert(!amd_gpu_regs_read(&regs,0x4bc8,4,&value) && value==99);
    assert(amd_gpu_regs_read(&regs,0x4b94,4,&value) && value==32);
    assert(amd_gpu_regs_write(&regs,0x4a28,4,0));
    assert(amd_sdma_queue_service(&q)==AMD_SDMA_OK && m.bytes[0x2000]==0xef && q.ring.rptr==32);
    /* Relocation must not leave a stale doorbell mapping. */
    assert(pci_memory_bar_write(&apertures.bars[1],0,4,0xd2000000));
    const uint32_t fill_work[]={0x8000000b,0x2004,0,0x12345678,7,0x20000,0,0};
    for(unsigned i=0;i<8;i++)put32(m.bytes+0x1020+i*4,fill_work[i]);
    bell[0]=64;
    routing=0;
    assert(amd_gpu_apertures_write(&apertures,true,0xd1003780,&routing,4));
    assert(!amd_gpu_apertures_write(&apertures,true,0xd2000200,bell,8) && q.ring.wptr==32);
    routing=1;
    assert(amd_gpu_apertures_write(&apertures,true,0xd1003780,&routing,4));
    routing=0x00040210;
    assert(amd_gpu_apertures_write(&apertures,true,0xd1003bc0,&routing,4));
    assert(!amd_gpu_apertures_write(&apertures,true,0xd2000200,bell,8) && q.ring.wptr==32);
    routing=0x00040200;
    assert(amd_gpu_apertures_write(&apertures,true,0xd1003bc0,&routing,4));
    assert(!amd_gpu_apertures_write(&apertures,true,0xd0000200,bell,8) && q.ring.wptr==32);
    assert(amd_gpu_apertures_write(&apertures,true,0xd2000200,bell,8));
    assert(amd_sdma_queue_service(&q)==AMD_SDMA_OK && m.bytes[0x2004]==0x78 && q.ring.rptr==64);
    const uint8_t filled[]={0x78,0x56,0x34,0x12,0x78,0x56,0x34,0x12};
    assert(!memcmp(m.bytes+0x2004,filled,8) && m.bytes[0x200c]==0 && m.bytes[0x3000]==64);
    assert(!amd_gpu_regs_write(&regs,0x4bc8,4,0x40000000)); /* unknown CAPTURED semantics */
    assert(amd_gpu_regs_write(&regs,0x4a28,4,1));
    assert(!amd_gpu_regs_write(&regs,0x4c2c,4,0x204)); /* not a 64-bit slot */
    assert(amd_gpu_regs_write(&regs,0x4bc8,4,0));
    assert(!amd_gpu_regs_read(&regs,0x4bc8,4,&value)); /* disable does not invent status reset */
    assert(amd_gpu_regs_write(&regs,0x4bc8,4,0x10000000));
    bell[4]=1;
    assert(amd_gpu_apertures_write(&apertures,true,0xd2000200,bell,8));
    assert(q.ring.wptr==UINT64_C(0x100000040));
    assert(amd_gpu_regs_read(&regs,0x4b98,4,&value) && value==1);
    q.executor.stopped=true;bell[0]=96;
    assert(!amd_gpu_apertures_write(&apertures,true,0xd2000200,bell,8) && q.ring.wptr==UINT64_C(0x100000040));
    free(ram);
    puts("AMD SDMA queue register tests passed");return 0;
}
