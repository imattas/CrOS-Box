#include "amd_gpu_memory.h"
#include "amd_sdma.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void put32(uint8_t *p,uint32_t v) { for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i)); }
static void setup(struct amd_gpu_memory *m,uint32_t root) {
    const uint32_t a[]={0x69b00,0x69cac,0x69cb0,0x69d2c,0x69d30,0x69dac,0x69db0};
    const uint32_t v[]={1,root,0,0x80000,0,0x80002,0};
    for(unsigned i=0;i<7;i++)assert(amd_gpu_mmhub_write(&m->hub,a[i],v[i]));
}
int main(void) {
    uint8_t vram[0x4000]={0},ram[0x4000]={0};struct amd_gpu_memory m;
    assert(amd_gpu_memory_init(&m,(struct amd_gpu_memory_space){vram,0x10000,sizeof vram},
        (struct amd_gpu_memory_space){ram,0x10000,sizeof ram}));
    /* Identical physical addresses in different spaces must not alias. */
    put32(vram,0x11061);put32(vram+8,0x11067);put32(vram+16,0x12061);
    for(unsigned i=0;i<3;i++)put32(vram+8*i+4,0x06000000); /* GFX9 MTYPE_UC=3 */
    setup(&m,0x10001);
    uint32_t value=0x12345678,result=0;
    assert(amd_gpu_memory_write(&m,0x80000000,&value,4));
    assert(!memcmp(vram+0x1000,&value,4) && ram[0x1000]==0);
    value=0xabcdef01;assert(amd_gpu_memory_write(&m,0x80001000,&value,4));
    assert(!memcmp(ram+0x1000,&value,4) && vram[0x1000]==0x78);
    assert(amd_gpu_memory_read(&m,0x80001000,&result,4) && result==value);
    /* A system root with snooping reads RAM's PTE, not the VRAM lookalike. */
    put32(ram,0x12067);put32(ram+4,0x06000000);setup(&m,0x10007);
    value=0x98765432;assert(amd_gpu_memory_write(&m,0x80000000,&value,4));
    assert(!memcmp(ram+0x2000,&value,4) && vram[0x2000]==0);
    /* Real SDMA COPY crosses address spaces; FENCE follows completed data. */
    setup(&m,0x10001);uint8_t commands[44]={0};
    const uint32_t words[]={1,3,0,0x80000000,0,0x80001000,0,5,0x80002000,0,0x76543210};
    for(unsigned i=0;i<11;i++)put32(commands+4*i,words[i]);
    struct amd_sdma d={.context=&m,.read=amd_gpu_memory_read,.write=amd_gpu_memory_write};size_t done;
    assert(amd_sdma_execute(&d,commands,sizeof commands,&done)==AMD_SDMA_OK && done==44);
    assert(!memcmp(vram+0x1000,ram+0x1000,4) && vram[0x2000]==0x10);
    /* SDMA waits on CPU-visible system RAM through MMHUB/GART, then writes a
     * fence into a distinct VRAM mapping. CPU changes must be observed. */
    uint8_t poll[40];
    const uint32_t wait_words[]={0xd0000008,0x80001000,0,0x80000000,UINT32_MAX,
        0x0fff000a,5,0x80002004,0,0x12345678};
    for(unsigned i=0;i<10;i++)put32(poll+4*i,wait_words[i]);
    put32(ram+0x1000,0x7fffffff);
    assert(amd_sdma_execute(&d,poll,sizeof poll,&done)==AMD_SDMA_WAIT && done==0);
    assert(vram[0x2004]==0);
    put32(ram+0x1000,0x80000000);
    assert(amd_sdma_advance_poll_ticks(&d,10));
    assert(amd_sdma_execute(&d,poll,sizeof poll,&done)==AMD_SDMA_OK && done==40);
    assert(vram[0x2004]==0x78 && ram[0x2004]==0);
    /* A translation permission failure cannot be interpreted as comparison
     * success, even after a previously successful mapped-memory poll. */
    put32(vram+8,0x11047);put32(vram+0x2004,0);
    assert(amd_sdma_execute(&d,poll,sizeof poll,&done)==AMD_SDMA_MEMORY && d.stopped);
    assert(vram[0x2004]==0);put32(vram+8,0x11067);
    /* Unsupported caching, permissions, holes, page crossings preserve output. */
    result=99;put32(vram+4,0x02000000);
    assert(!amd_gpu_memory_read(&m,0x80000000,&result,4) && result==99);
    put32(vram+4,0x06000000);put32(vram,0x11001);
    assert(!amd_gpu_memory_read(&m,0x80000000,&result,4) && result==99);
    put32(vram,0xf061);assert(!amd_gpu_memory_read(&m,0x80000000,&result,4) && result==99);
    put32(vram,0x14061);assert(!amd_gpu_memory_read(&m,0x80000000,&result,4) && result==99);
    put32(vram,0x11061);assert(!amd_gpu_memory_read(&m,0x80000fff,&result,4) && result==99);
    assert(!amd_gpu_memory_write(&m,0x80000000,NULL,4));
    assert(!amd_gpu_memory_read(&m,0x80000000,&result,0));
    struct amd_gpu_memory before=m;
    assert(!amd_gpu_memory_init(&m,(struct amd_gpu_memory_space){vram,UINT64_MAX,8},m.system));
    assert(!memcmp(&m,&before,sizeof m));
    /* No system window is a supported configuration, not an alias to VRAM. */
    assert(amd_gpu_memory_init(&m,m.vram,(struct amd_gpu_memory_space){0}));setup(&m,0x10001);
    assert(!amd_gpu_memory_read(&m,0x80001000,&result,4) && result==99);
    setup(&m,0x10007);assert(!amd_gpu_memory_read(&m,0x80000000,&result,4) && result==99);
    puts("AMD GPU VRAM/system memory tests passed");return 0;
}
