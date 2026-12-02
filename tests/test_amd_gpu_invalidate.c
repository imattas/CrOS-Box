#include "amd_gpu_memory.h"
#include "amd_sdma.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void put(uint8_t *p,uint32_t v) { for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i)); }
static bool reject(void *ctx) { (void)ctx;return false; }
int main(void) {
    uint8_t vram[0x4000]={0};struct amd_gpu_memory m;
    assert(amd_gpu_memory_init(&m,(struct amd_gpu_memory_space){vram,0,sizeof vram},(struct amd_gpu_memory_space){0}));
    const uint32_t addresses[]={0x69b00,0x69cac,0x69cb0,0x69d2c,0x69d30,0x69dac,0x69db0};
    const uint32_t values[]={1,0x1001,0,8,0,8,0};
    for(unsigned i=0;i<7;i++)assert(amd_gpu_mmhub_write(&m.hub,addresses[i],values[i]));
    put(vram+0x1000,0x2061);put(vram+0x1004,0x06000000);
    put(vram+0x2000,0x11223344);put(vram+0x3000,0x55667788);
    uint32_t v=99;
    assert(!amd_gpu_mmhub_poll(&m.hub,0x69bd4,1,&v) && v==99);
    amd_gpu_memory_translation_cache(&m,true);
    assert(amd_gpu_memory_read(&m,0x8000,&v,4) && v==0x11223344);
    put(vram+0x1000,0x3061);
    assert(amd_gpu_memory_read(&m,0x8000,&v,4) && v==0x11223344); /* stale until invalidated */
    struct amd_gpu_mmhub before=m.hub;
    assert(!amd_gpu_mmhub_write(&m.hub,0x69b8c,0x7c0002)); /* unsupported VMID */
    assert(!amd_gpu_mmhub_write(&m.hub,0x69b8c,0x7d0001)); /* unsupported flush type */
    assert(!amd_gpu_mmhub_write(&m.hub,0x69b8c,1)); /* incomplete invalidation flags */
    assert(!memcmp(&before,&m.hub,sizeof before) && m.cache_valid);
    m.hub.invalidate=NULL;
    assert(!amd_gpu_mmhub_write(&m.hub,0x69b8c,0x7c0001) && m.cache_valid);
    m.hub.invalidate=reject;
    assert(!amd_gpu_mmhub_write(&m.hub,0x69b8c,0x7c0001) && m.cache_valid && !m.hub.invalidate_ack_known);
    m.hub=before;
    const uint32_t commands[]={0xf000000e,0x1a6e3,0x7c0001,
        0x30000008,0x69bd4,0,1,1,0x0fff000a,
        1,3,0,0x8000,0,0x8004,0,5,0x8008,0,0xaabbccdd};
    uint8_t packet[sizeof commands];for(unsigned i=0;i<20;i++)put(packet+4*i,commands[i]);
    struct amd_sdma d={.context=&m,.read=amd_gpu_memory_read,.write=amd_gpu_memory_write,
        .register_context=&m.hub,.write_register=amd_gpu_mmhub_write,.read_register_masked=amd_gpu_mmhub_poll};
    size_t done=0;assert(amd_sdma_execute(&d,packet,sizeof packet,&done)==AMD_SDMA_OK && done==sizeof packet);
    assert(vram[0x3004]==0x88 && vram[0x3007]==0x55 && vram[0x3008]==0xdd && vram[0x2004]==0);
    v=99;assert(amd_gpu_mmhub_poll(&m.hub,0x69bd4,1,&v) && v==1);
    v=99;assert(!amd_gpu_mmhub_read(&m.hub,0x69bd4,&v) && v==99);
    assert(!amd_gpu_mmhub_poll(&m.hub,0x69bd4,0x10001,&v) && v==99); /* semaphore unknown */
    assert(!amd_gpu_mmhub_poll(&m.hub,0x69bd4,3,&v) && v==99); /* other VMID unknown */
    assert(!amd_gpu_mmhub_write(&m.hub,0x69bd4,1));
    assert(amd_gpu_mmhub_poll(&m.hub,0x69b00,1,&v) && v==1);
    /* A new request must discard a new stale entry, not reuse an old ACK. */
    assert(amd_gpu_memory_read(&m,0x8000,&v,4) && v==0x55667788);
    put(vram+0x1000,0x2061);
    assert(amd_gpu_memory_read(&m,0x8000,&v,4) && v==0x55667788);
    assert(amd_gpu_mmhub_write(&m.hub,0x69b8c,0x7c0001));
    assert(amd_gpu_memory_read(&m,0x8000,&v,4) && v==0x11223344);
    assert(!amd_gpu_memory_read(&m,0x8fff,&v,4)); /* cache hit still checks page size */
    put(vram+0x1000,0x2021);v=0xdeadbeef;
    assert(!amd_gpu_memory_write(&m,0x8000,&v,4)); /* read-cache entry cannot authorize writes */
    assert(vram[0x2000]==0x44);
    /* Driver allocation is dynamic; ENG17 is separately used for GART flushes. */
    assert(amd_gpu_memory_init(&m,m.vram,(struct amd_gpu_memory_space){0}));
    for(unsigned i=0;i<7;i++)assert(amd_gpu_mmhub_write(&m.hub,addresses[i],values[i]));
    amd_gpu_memory_translation_cache(&m,true);put(vram+0x1000,0x2061);
    uint32_t current=0x11223344;
    for(unsigned eng=0;eng<18;eng++) {
        assert(amd_gpu_memory_read(&m,0x8000,&v,4) && v==current);
        uint32_t next=current==0x11223344?0x55667788:0x11223344;
        put(vram+0x1000,next==0x11223344?0x2061:0x3061);
        assert(amd_gpu_memory_read(&m,0x8000,&v,4) && v==current);
        assert(!amd_gpu_mmhub_write(&m.hub,0x69b8c+4*eng+1,0x7c0001));
        assert(amd_gpu_mmhub_write(&m.hub,0x69b8c+4*eng,0x7c0001));
        assert(amd_gpu_memory_read(&m,0x8000,&v,4) && v==next);current=next;
        for(unsigned bank=0;bank<18;bank++) {
            v=99;bool ok=amd_gpu_mmhub_poll(&m.hub,0x69bd4+4*bank,1,&v);
            assert(ok==(bank<=eng) && v==(ok?1u:99u));
            v=99;assert(!amd_gpu_mmhub_read(&m.hub,0x69bd4+4*bank,&v) && v==99);
        }
    }
    v=99;assert(!amd_gpu_mmhub_poll(&m.hub,0x69bd4+18*4,1,&v) && v==99);
    assert(!amd_gpu_mmhub_poll(&m.hub,0x69bd5,1,&v) && v==99);
    before=m.hub;
    assert(!amd_gpu_mmhub_write(&m.hub,0x69b8c+18*4,0x7c0001));
    assert(!amd_gpu_mmhub_write(&m.hub,0x69b8c+17*4,0x7c0002));
    assert(!memcmp(&before,&m.hub,sizeof before));
    puts("AMD MMHUB invalidation/cache tests passed");return 0;
}
