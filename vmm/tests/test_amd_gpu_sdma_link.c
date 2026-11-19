#include "amd_gpu_sdma_link.h"
#include "amd_gpu_gart.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

struct memory { uint8_t *bytes;struct amd_gpu_mmhub hub;unsigned reads,writes; };
static void put32(uint8_t *p,uint32_t v) { for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i)); }
static bool table(void *ctx,uint64_t a,uint8_t out[8]) {
    struct memory *m=ctx;if(a<0x1000 || a>0x1010)return false;
    memcpy(out,m->bytes+a,8);return true;
}
static bool transfer(struct memory *m,uint64_t a,void *data,size_t n,bool write) {
    struct amd_gpu_gart_translation t;
    if(amd_gpu_mmhub_translate(&m->hub,a,n,write?AMD_GART_WRITE:AMD_GART_READ,&t)!=AMD_GART_OK ||
       t.system || t.snooped || t.memory_type || t.physical>=0x100000 || n>0x100000-t.physical)return false;
    if(write)memcpy(m->bytes+t.physical,data,n);
    else memcpy(data,m->bytes+t.physical,n);
    return true;
}
static bool read_memory(void *ctx,uint64_t a,void *out,size_t n) {
    struct memory *m=ctx;m->reads++;return transfer(m,a,out,n,false);
}
static bool write_memory(void *ctx,uint64_t a,const void *in,size_t n) {
    struct memory *m=ctx;m->writes++;return transfer(m,a,(void *)in,n,true);
}
static void reg(struct amd_gpu_apertures *a,uint32_t offset,uint32_t v) {
    assert(amd_gpu_apertures_write(a,true,UINT64_C(0xd1000000)+offset,&v,4));
}
int main(void) {
    struct memory m={0};m.bytes=calloc(1,0x100000);assert(m.bytes);
    assert(amd_gpu_mmhub_init(&m.hub,&m,table));
    struct pci_memory_bar bars[3];
    assert(pci_memory_bar_init(&bars[0],0x100000,0xc0000000,true,true));
    assert(pci_memory_bar_init(&bars[1],0x2000,0xd0000000,true,true));
    assert(pci_memory_bar_init(&bars[2],0x80000,0xd1000000,false,false));
    struct amd_gpu_apertures a;assert(amd_gpu_apertures_init(&a,m.bytes,0x100000,0,3,bars));
    a.nbio.strap_known=false;
    struct amd_sdma executor={&m,read_memory,write_memory,false};
    struct amd_sdma_queue q;assert(amd_sdma_queue_init(&q,&executor));
    struct amd_gpu_sdma_link link={0};
    struct amd_gpu_apertures unchanged=a;
    assert(!amd_gpu_sdma_link_bind(NULL,&a,&q));
    assert(!amd_gpu_sdma_link_bind(&link,NULL,&q));
    assert(!amd_gpu_sdma_link_bind(&link,&a,NULL));
    assert(!memcmp(&a,&unchanged,sizeof a) && !link.apertures && !link.queue);
    assert(amd_gpu_sdma_link_service(&link,true)==AMD_SDMA_CONFIG);
    assert(amd_gpu_sdma_link_bind(&link,&a,&q));
    assert(amd_gpu_sdma_link_bind_mmhub(&link,&m.hub));
    assert(!amd_gpu_sdma_link_bind_mmhub(&link,&m.hub));
    struct amd_gpu_sdma_link other={0};
    assert(!amd_gpu_sdma_link_bind(&other,&a,&q) && !other.apertures && !other.queue);
    uint32_t value=99;
    assert(!amd_gpu_apertures_read(&a,true,0xd10034bc,&value,4) && value==99);
    assert(!amd_gpu_apertures_read(&a,true,0xd1004c54,&value,4) && value==99);
    assert(!amd_gpu_apertures_write(&a,true,0xd1004c54,&value,4));
    assert(amd_gpu_nbio_init_doorbells(&a.nbio,0,0));
    /* CPU writes real PTEs and commands through BAR0. GPU addresses differ. */
    uint8_t ptes[24]={0};put32(ptes,0x4061);put32(ptes+8,0x7061);put32(ptes+16,0x9061);
    assert(amd_gpu_apertures_write(&a,true,0xc0001000,ptes,sizeof ptes));
    uint8_t commands[64]={0};
    const uint32_t packet[]={0x8000000b,0x80001000,0,0x12345678,7,
        5,0x80002000,0,0xabcdef01,0x60000,0,0,0,0,0,0};
    for(unsigned i=0;i<16;i++)put32(commands+4*i,packet[i]);
    assert(amd_gpu_apertures_write(&a,true,0xc0004000,commands,64));
    reg(&a,0x69cac,0x1001);reg(&a,0x69cb0,0);
    reg(&a,0x69d2c,0x80000);reg(&a,0x69d30,0);
    reg(&a,0x69dac,0x80002);reg(&a,0x69db0,0);reg(&a,0x69b00,1);
    reg(&a,0x4b80,0x100c);reg(&a,0x4b84,0x800000);reg(&a,0x4ba4,0x80002010);
    reg(&a,0x4c2c,0x200);reg(&a,0x4bc8,0x10000000);
    reg(&a,0x3780,1);reg(&a,0x3bc0,0x00040200);
    /* INDEX2/DATA2 must route to the same queue as direct BAR5. */
    reg(&a,0x38,0x4b80);reg(&a,0x3c,0x100d);reg(&a,0x4a28,0);
    assert(amd_gpu_apertures_read(&a,true,0xd1004b80,&value,4) && value==0x100d);
    uint8_t bell[8]={64};
    assert(!amd_gpu_apertures_write(&a,false,0xd0000200,bell,8) && q.ring.wptr==0);
    assert(amd_gpu_apertures_write(&a,true,0xd0000200,bell,8));
    assert(amd_gpu_sdma_link_service(&link,false)==AMD_SDMA_OK && !m.reads && !m.writes);
    assert(amd_gpu_sdma_link_service(&link,true)==AMD_SDMA_OK && q.ring.rptr==64);
    uint8_t pixels[8];const uint8_t expected[]={0x78,0x56,0x34,0x12,0x78,0x56,0x34,0x12};
    assert(amd_gpu_apertures_read(&a,true,0xc0007000,pixels,8) && !memcmp(pixels,expected,8));
    assert(amd_gpu_apertures_read(&a,true,0xc0009000,&value,4) && value==0xabcdef01);
    assert(amd_gpu_apertures_read(&a,true,0xc0009010,&value,4) && value==64);
    assert(m.bytes[0]==0 && m.bytes[0x2000]==0); /* no accidental identity mapping */
    /* Revoke second-page writes; first-page effects remain but no later fence. */
    put32(ptes+8,0x7021);
    assert(amd_gpu_apertures_write(&a,true,0xc0001000,ptes,sizeof ptes));
    put32(commands+4,0x80000ffc);put32(commands+24,0x80002004);
    assert(amd_gpu_apertures_write(&a,true,0xc0004040,commands,64));
    bell[0]=128;assert(amd_gpu_apertures_write(&a,true,0xd0000200,bell,8));
    unsigned reads=m.reads,writes=m.writes;
    assert(amd_gpu_sdma_link_service(&link,false)==AMD_SDMA_OK && q.ring.rptr==64);
    assert(m.reads==reads && m.writes==writes && m.bytes[0x4ffc]==0);
    assert(amd_gpu_sdma_link_service(&link,true)==AMD_SDMA_MEMORY && q.ring.rptr==64);
    assert(!memcmp(m.bytes+0x4ffc,expected,4) && m.bytes[0x9004]==0 && m.bytes[0x9010]==64);
    assert(amd_gpu_sdma_link_service(&link,true)==AMD_SDMA_STOPPED);
    assert(amd_gpu_sdma_link_service(&link,false)==AMD_SDMA_STOPPED);
    free(m.bytes);puts("AMD GPU linked MMIO/GART/SDMA tests passed");return 0;
}
