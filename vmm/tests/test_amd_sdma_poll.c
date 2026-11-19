#include "amd_sdma_ring.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct memory { uint8_t data[1024];unsigned polls,prefix_writes,register_reads;uint32_t reg;bool fail; };
static void put(uint8_t *p,uint32_t v) { for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i)); }
static bool read_memory(void *ctx,uint64_t a,void *out,size_t n) {
    struct memory *m=ctx;if(m->fail || a>=sizeof m->data || n>sizeof m->data-a)return false;
    if(a==0x220 && n==4)m->polls++;
    memcpy(out,m->data+a,n);return true;
}
static bool write_memory(void *ctx,uint64_t a,const void *in,size_t n) {
    struct memory *m=ctx;if(a>=sizeof m->data || n>sizeof m->data-a)return false;
    if(a==0x210)m->prefix_writes++;
    memcpy(m->data+a,in,n);return true;
}
static bool read_register(void *ctx,uint32_t a,uint32_t *v) {
    struct memory *m=ctx;m->register_reads++;
    if(m->fail || a!=0x69b00)return false;
    *v=m->reg;return true;
}
static struct amd_sdma init(struct memory *m) {
    memset(m,0,sizeof *m);
    return (struct amd_sdma){.context=m,.read=read_memory,.write=write_memory,
        .register_context=m,.read_register=read_register};
}
static void words(uint8_t *p,const uint32_t *v,size_t n) { for(size_t i=0;i<n;i++)put(p+4*i,v[i]); }
int main(void) {
    struct memory m;struct amd_sdma d=init(&m);size_t done;
    const uint32_t stream[]={2,0x210,0,0,0x12345678,
        0xb0000008,0x220,0,7,0xff,0x0fff000a,5,0x230,0,0xabcdef01};
    words(m.data,stream,15);
    struct amd_sdma_ring ring={.base=0,.bytes=256,.rptr=0,.wptr=60,.writeback=0x300,.writeback_enabled=true};
    assert(amd_sdma_ring_run(&d,&ring)==AMD_SDMA_WAIT && ring.rptr==20 && !d.stopped);
    assert(m.prefix_writes==1 && m.polls==1 && m.data[0x230]==0 && m.data[0x300]==20);
    put(m.data+0x220,0x107);assert(amd_sdma_advance_poll_ticks(&d,9));
    assert(amd_sdma_ring_run(&d,&ring)==AMD_SDMA_WAIT && m.polls==1 && ring.rptr==20);
    assert(amd_sdma_advance_poll_ticks(&d,1));
    assert(amd_sdma_ring_run(&d,&ring)==AMD_SDMA_OK && ring.rptr==60 && !d.poll.active);
    assert(m.prefix_writes==1 && m.polls==2 && m.data[0x230]==1 && m.data[0x300]==60);
    /* Register addresses are already byte addresses, unlike SRBM_WRITE. */
    uint8_t packet[40];const uint32_t regpoll[]={0x30000008,0x69b00,0,1,1,0x0fff000a,5,0x230,0,7};
    words(packet,regpoll,10);d=init(&m);
    assert(amd_sdma_execute(&d,packet,40,&done)==AMD_SDMA_WAIT && done==0 && !d.stopped);
    m.reg=3;assert(amd_sdma_advance_poll_ticks(&d,10));
    assert(amd_sdma_execute(&d,packet,40,&done)==AMD_SDMA_OK && done==40 && m.data[0x230]==7);
    assert(m.register_reads==2);
    for(size_t n=1;n<24;n++) {
        d=init(&m);assert(amd_sdma_execute(&d,packet,n,&done)==AMD_SDMA_TRUNCATED && !m.register_reads);
    }
    d=init(&m);m.fail=true;
    assert(amd_sdma_execute(&d,packet,40,&done)==AMD_SDMA_REGISTER && d.stopped && !m.data[0x230]);
    d=init(&m);words(packet,regpoll,10);put(packet,0xb0000008);put(packet+4,0x220);m.fail=true;
    assert(amd_sdma_execute(&d,packet,40,&done)==AMD_SDMA_MEMORY && !m.data[0x230]);
    d=init(&m);put(packet+4,0x221);
    assert(amd_sdma_execute(&d,packet,40,&done)==AMD_SDMA_RANGE && !m.polls);
    words(packet,regpoll,10);
    d=init(&m);d.read_register=NULL;
    assert(amd_sdma_execute(&d,packet,40,&done)==AMD_SDMA_UNSUPPORTED);
    const uint32_t bad_headers[]={0x34000008,0x20000008,0x30000108,0x30010008};
    for(unsigned i=0;i<4;i++) {
        d=init(&m);words(packet,regpoll,10);put(packet,bad_headers[i]);
        assert(amd_sdma_execute(&d,packet,40,&done)==AMD_SDMA_UNSUPPORTED && !m.register_reads);
    }
    d=init(&m);words(packet,regpoll,10);put(packet+20,0x0001000a);
    assert(amd_sdma_execute(&d,packet,40,&done)==AMD_SDMA_UNSUPPORTED); /* finite timeout unmodeled */
    d=init(&m);words(packet,regpoll,10);put(packet+12,2);
    assert(amd_sdma_execute(&d,packet,40,&done)==AMD_SDMA_UNSUPPORTED); /* reference outside mask */
    d=init(&m);words(packet,regpoll,10);
    assert(amd_sdma_execute(&d,packet,40,&done)==AMD_SDMA_WAIT);
    for(unsigned i=0;i<3;i++) {
        assert(amd_sdma_advance_poll_ticks(&d,10));
        assert(amd_sdma_execute(&d,packet,40,&done)==AMD_SDMA_WAIT && !d.stopped && !m.data[0x230]);
    }
    put(packet+12,0);
    assert(amd_sdma_execute(&d,packet,40,&done)==AMD_SDMA_CONFIG && d.stopped); /* changed in-flight packet */
    d=init(&m);d.poll_ticks=UINT64_MAX-1;
    assert(!amd_sdma_advance_poll_ticks(&d,2) && d.poll_ticks==UINT64_MAX-1);
    /* IB polls reject until suspended-child execution state is modeled. */
    d=init(&m);words(m.data+0x100,regpoll,10);
    const uint32_t ib[]={0,0,4,0x100,0,10,0,0};uint8_t indirect[32];words(indirect,ib,8);
    assert(amd_sdma_execute(&d,indirect,32,&done)==AMD_SDMA_UNSUPPORTED && done==8 && !m.register_reads);
    puts("AMD SDMA pending poll tests passed");return 0;
}
