#include "amd_gpu_sdma_link.h"
#include "amd_gpu_gart.h"
#include "amd_gpu_memory.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

struct memory { uint8_t *bytes;struct amd_gpu_memory dma;unsigned reads,writes; };
static void put32(uint8_t *p,uint32_t v) { for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i)); }
static bool read_memory(void *ctx,uint64_t a,void *out,size_t n) {
    struct memory *m=ctx;m->reads++;return amd_gpu_memory_read(&m->dma,a,out,n);
}
static bool write_memory(void *ctx,uint64_t a,const void *in,size_t n) {
    struct memory *m=ctx;m->writes++;return amd_gpu_memory_write(&m->dma,a,in,n);
}
static void reg(struct amd_gpu_apertures *a,uint32_t offset,uint32_t v) {
    assert(amd_gpu_apertures_write(a,true,UINT64_C(0xd1000000)+offset,&v,4));
}
int main(void) {
    struct memory m={0};m.bytes=calloc(1,0x100000);assert(m.bytes);
    assert(amd_gpu_memory_init(&m.dma,(struct amd_gpu_memory_space){m.bytes,0,0x100000},
        (struct amd_gpu_memory_space){0}));
    struct pci_memory_bar bars[3];
    assert(pci_memory_bar_init(&bars[0],0x100000,0xc0000000,true,true));
    assert(pci_memory_bar_init(&bars[1],0x2000,0xd0000000,true,true));
    assert(pci_memory_bar_init(&bars[2],0x80000,0xd1000000,false,false));
    struct amd_gpu_apertures a;assert(amd_gpu_apertures_init(&a,m.bytes,0x100000,0,3,bars));
    a.nbio.strap_known=false;
    struct amd_sdma executor={.context=&m,.read=read_memory,.write=write_memory};
    struct amd_sdma_queue q;assert(amd_sdma_queue_init(&q,&executor));
    struct amd_gpu_sdma_link link={0};
    struct amd_gpu_apertures unchanged=a;
    assert(!amd_gpu_sdma_link_bind(NULL,&a,&q));
    assert(!amd_gpu_sdma_link_bind(&link,NULL,&q));
    assert(!amd_gpu_sdma_link_bind(&link,&a,NULL));
    assert(!memcmp(&a,&unchanged,sizeof a) && !link.apertures && !link.queue);
    assert(amd_gpu_sdma_link_service(&link,true)==AMD_SDMA_CONFIG);
    assert(amd_gpu_sdma_link_bind(&link,&a,&q));
    assert(amd_gpu_sdma_link_bind_mmhub(&link,&m.dma.hub));
    assert(!amd_gpu_sdma_link_bind_mmhub(&link,&m.dma.hub));
    struct amd_gpu_sdma_link other={0};
    assert(!amd_gpu_sdma_link_bind(&other,&a,&q) && !other.apertures && !other.queue);
    uint32_t value=99;
    assert(!amd_gpu_apertures_read(&a,true,0xd10034bc,&value,4) && value==99);
    assert(!amd_gpu_apertures_read(&a,true,0xd1004c54,&value,4) && value==99);
    assert(!amd_gpu_apertures_write(&a,true,0xd1004c54,&value,4));
    assert(amd_gpu_nbio_init_doorbells(&a.nbio,0,0));
    /* CPU writes real PTEs and commands through BAR0. GPU addresses differ. */
    uint8_t ptes[24]={0};put32(ptes,0x4061);put32(ptes+8,0x7061);put32(ptes+16,0x9061);
    for(unsigned i=0;i<3;i++)put32(ptes+8*i+4,0x06000000); /* MTYPE_UC */
    assert(amd_gpu_apertures_write(&a,true,0xc0001000,ptes,sizeof ptes));
    uint8_t commands[96]={0};
    const uint32_t packet[]={0x30000008,0x69dac,0,0x80001,0xffffffff,0x0fff000a,
        0xf000000e,0x1a76b,0x80002,
        0x8000000b,0x80001000,0,0x12345678,7,
        5,0x80002000,0,0xabcdef01,0x50000,0,0,0,0,0};
    for(unsigned i=0;i<24;i++)put32(commands+4*i,packet[i]);
    assert(amd_gpu_apertures_write(&a,true,0xc0004000,commands,sizeof commands));
    reg(&a,0x69cac,0x1001);reg(&a,0x69cb0,0);
    reg(&a,0x69d2c,0x80000);reg(&a,0x69d30,0);
    reg(&a,0x69dac,0x80000);reg(&a,0x69db0,0);reg(&a,0x69b00,1);
    reg(&a,0x4b80,0x100c);reg(&a,0x4b84,0x800000);reg(&a,0x4ba4,0x80002010);
    reg(&a,0x4c2c,0x200);reg(&a,0x4bc8,0x10000000);
    reg(&a,0x3780,1);reg(&a,0x3bc0,0x00040200);
    /* INDEX2/DATA2 must route to the same queue as direct BAR5. */
    reg(&a,0x38,0x4b80);reg(&a,0x3c,0x100d);reg(&a,0x4a28,0);
    struct amd_sdma_queue before=q;
    assert(!q.executor.write_register(q.executor.register_context,0x4a28,1));
    assert(!q.executor.write_register(q.executor.register_context,0x3780,0));
    assert(!memcmp(&q,&before,sizeof q) && a.nbio.doorbell_aperture==1);
    assert(amd_gpu_apertures_read(&a,true,0xd1004b80,&value,4) && value==0x100d);
    uint8_t bell[8]={96};
    assert(!amd_gpu_apertures_write(&a,false,0xd0000200,bell,8) && q.ring.wptr==0);
    assert(amd_gpu_apertures_write(&a,true,0xd0000200,bell,8));
    assert(amd_gpu_sdma_link_service(&link,false)==AMD_SDMA_OK && !m.reads && !m.writes);
    assert(amd_gpu_apertures_read(&a,true,0xd1069dac,&value,4) && value==0x80000);
    assert(amd_gpu_sdma_link_service(&link,true)==AMD_SDMA_WAIT && q.ring.rptr==0 && !m.writes);
    reg(&a,0x69dac,0x80001);
    assert(amd_sdma_advance_poll_ticks(&q.executor,9));
    assert(amd_gpu_sdma_link_service(&link,true)==AMD_SDMA_WAIT && q.ring.rptr==0 && !m.writes);
    assert(amd_sdma_advance_poll_ticks(&q.executor,1));
    assert(amd_gpu_sdma_link_service(&link,true)==AMD_SDMA_OK && q.ring.rptr==96);
    assert(amd_gpu_apertures_read(&a,true,0xd1069dac,&value,4) && value==0x80002);
    uint8_t pixels[8];const uint8_t expected[]={0x78,0x56,0x34,0x12,0x78,0x56,0x34,0x12};
    assert(amd_gpu_apertures_read(&a,true,0xc0007000,pixels,8) && !memcmp(pixels,expected,8));
    assert(amd_gpu_apertures_read(&a,true,0xc0009000,&value,4) && value==0xabcdef01);
    assert(amd_gpu_apertures_read(&a,true,0xc0009010,&value,4) && value==96);
    assert(m.bytes[0]==0 && m.bytes[0x2000]==0); /* no accidental identity mapping */
    /* Revoke second-page writes; first-page effects remain but no later fence. */
    put32(ptes+8,0x7021);
    assert(amd_gpu_apertures_write(&a,true,0xc0001000,ptes,sizeof ptes));
    put32(commands+12,0x80002);put32(commands+40,0x80000ffc);put32(commands+60,0x80002004);
    assert(amd_gpu_apertures_write(&a,true,0xc0004060,commands,sizeof commands));
    bell[0]=192;assert(amd_gpu_apertures_write(&a,true,0xd0000200,bell,8));
    unsigned reads=m.reads,writes=m.writes;
    assert(amd_gpu_sdma_link_service(&link,false)==AMD_SDMA_OK && q.ring.rptr==96);
    assert(m.reads==reads && m.writes==writes && m.bytes[0x4ffc]==0);
    assert(amd_gpu_sdma_link_service(&link,true)==AMD_SDMA_MEMORY && q.ring.rptr==132);
    assert(!memcmp(m.bytes+0x4ffc,expected,4) && m.bytes[0x9004]==0 && m.bytes[0x9010]==132);
    assert(amd_gpu_sdma_link_service(&link,true)==AMD_SDMA_STOPPED);
    assert(amd_gpu_sdma_link_service(&link,false)==AMD_SDMA_STOPPED);
    free(m.bytes);puts("AMD GPU linked MMIO/GART/SDMA tests passed");return 0;
}
