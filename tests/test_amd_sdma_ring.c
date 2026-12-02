#include "amd_sdma_ring.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct memory { uint8_t bytes[16384]; unsigned reads,writes; bool fail_read,fail_wb; unsigned fail_read_number; };
static bool read_mem(void *ctx,uint64_t a,void *out,size_t n) {
    struct memory *m=ctx;m->reads++;
    assert(n && n<=4096-(a&4095));
    if(m->fail_read || m->reads==m->fail_read_number || a>=sizeof m->bytes || n>sizeof m->bytes-a)return false;
    memcpy(out,m->bytes+(size_t)a,n);return true;
}
static bool write_mem(void *ctx,uint64_t a,const void *in,size_t n) {
    struct memory *m=ctx;m->writes++;
    assert(n && n<=4096-(a&4095));
    if((m->fail_wb && a==0x3000) || a>=sizeof m->bytes || n>sizeof m->bytes-a)return false;
    memcpy(m->bytes+(size_t)a,in,n);return true;
}
static void put32(uint8_t *p,uint32_t v) { for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i)); }
static void submit(struct memory *m,const struct amd_sdma_ring *r,const uint32_t *words,size_t n) {
    for(size_t i=0;i<n;i++)put32(m->bytes+r->base+((r->rptr+4*i)&(r->bytes-1)),words[i]);
}
static struct amd_sdma init(struct memory *m) {
    memset(m,0,sizeof *m);return (struct amd_sdma){.context=m,.read=read_mem,.write=write_mem};
}
int main(void) {
    struct memory m;struct amd_sdma d=init(&m);
    struct amd_sdma_ring r={0x1000,256,248,280,0x3000,true};
    /* A complete 32-byte submission whose WRITE header crosses the ring end. */
    const uint32_t stream[]={2,0x2000,0,0,0xdeadbeef,0x20000,0,0};
    submit(&m,&r,stream,8);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_OK && r.rptr==280);
    assert(m.bytes[0x2000]==0xef && m.bytes[0x2003]==0xde);
    assert(m.bytes[0x3000]==0x18 && m.bytes[0x3001]==1);
    unsigned reads=m.reads,writes=m.writes;
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_OK && m.reads==reads && m.writes==writes);
    /* Prefix completion survives unsupported packet; fence remains untouched. */
    d=init(&m);r=(struct amd_sdma_ring){0x1000,256,0,40,0x3000,true};
    const uint32_t fault[]={2,0x2000,0,0,0xabcdef01,6,5,0x2004,0,0x1234};
    submit(&m,&r,fault,10);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_UNSUPPORTED && r.rptr==20 && d.stopped);
    assert(m.bytes[0x2000]==1 && m.bytes[0x2004]==0 && m.bytes[0x3000]==20);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_STOPPED && r.rptr==20);
    /* Failed writeback cannot roll back executed commands or permit retry. */
    d=init(&m);r=(struct amd_sdma_ring){0x1000,256,0,32,0x3000,true};
    submit(&m,&r,stream,8);m.fail_wb=true;
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_MEMORY && r.rptr==32 && d.stopped);
    assert(m.bytes[0x2000]==0xef && m.bytes[0x3000]==0);
    d=init(&m);r.rptr=0;submit(&m,&r,stream,8);m.fail_read=true;
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_MEMORY && r.rptr==0 && m.writes==0);
    /* Byte counter rollover differs from circular storage wrap. */
    d=init(&m);r=(struct amd_sdma_ring){0x1000,256,UINT64_MAX-15,16,0x3000,true};
    submit(&m,&r,stream,8);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_OK && r.rptr==16 && m.bytes[0x3000]==16);
    /* Ring fetch itself crosses a page boundary. */
    d=init(&m);r=(struct amd_sdma_ring){0x100,8192,3836,3868,0x3000,false};
    const uint32_t page_stream[]={2,0x2800,0,0,0xdeadbeef,0x20000,0,0};
    submit(&m,&r,page_stream,8);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_OK && r.rptr==3868 && m.bytes[0x3000]==0);
    assert(m.bytes[0x2800]==0xef);
    /* Invalid configurations must not touch memory or advance the consumer. */
    const struct amd_sdma_ring bad[]={
        {0x1001,256,0,32,0x3000,true},{0x1000,0,0,32,0x3000,true},
        {0x1000,260,0,32,0x3000,true},{0x1000,256,1,32,0x3000,true},
        {0x1000,256,0,33,0x3000,true},{0x1000,256,0,260,0x3000,true},
        {0x1000,256,32,0,0x3000,true},{UINT64_MAX-255,512,0,32,0x3000,true},
        {0x1000,256,0,32,0x3001,true},{0x1000,256,0,32,0x1000,true}
    };
    for(size_t i=0;i<sizeof bad/sizeof *bad;i++) {
        d=init(&m);r=bad[i];
        assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_CONFIG && r.rptr==bad[i].rptr);
        assert(d.stopped && m.reads==0 && m.writes==0);
    }
    /* Truncated padding is a host stop, never speculative pointer progress. */
    d=init(&m);r=(struct amd_sdma_ring){0x1000,256,0,4,0x3000,true};
    const uint32_t nop[]={0x20000};submit(&m,&r,nop,1);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_TRUNCATED && r.rptr==0 && m.writes==0);
    /* Padding payload must not be decoded as an independent instruction. */
    d=init(&m);r=(struct amd_sdma_ring){0x1000,256,0,12,0x3000,true};
    const uint32_t padding[]={0x20000,0xffffffff,6};submit(&m,&r,padding,3);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_OK && r.rptr==12 && m.bytes[0x3000]==12);
    /* Protection rejects self-modification and forged writeback commands. */
    for(unsigned target=0;target<2;target++) {
        d=init(&m);r=(struct amd_sdma_ring){0x1000,256,0,20,0x3000,true};
        const uint32_t write[]={2,target?0x3000:0x1000,0,0,0xdeadbeef};
        submit(&m,&r,write,5);
        assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_MEMORY && r.rptr==0 && m.writes==0);
    }
    /* Four-byte-aligned WB can straddle a page boundary. */
    d=init(&m);r=(struct amd_sdma_ring){0x1000,256,0,32,0x2ffc,true};
    submit(&m,&r,stream,8);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_OK && m.bytes[0x2ffc]==32 && m.bytes[0x3000]==0);
    d=init(&m);r.rptr=0;submit(&m,&r,stream,8);m.fail_wb=true;
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_MEMORY && r.rptr==32 && d.stopped);
    assert(m.bytes[0x2ffc]==32 && m.bytes[0x3000]==0 && m.bytes[0x2000]==0xef);
    /* Later snapshot failure must not execute even the earlier fetched bytes. */
    d=init(&m);r=(struct amd_sdma_ring){0x1000,256,248,280,0x3000,true};
    submit(&m,&r,stream,8);m.fail_read_number=2;
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_MEMORY && r.rptr==248 && m.writes==0);
    /* A memory fault after a successful packet still reports that prefix. */
    d=init(&m);r=(struct amd_sdma_ring){0x1000,256,0,52,0x3000,true};
    const uint32_t mem_fault[]={2,0x2000,0,0,0xabcdef01,5,0x4000,0,7,5,0x2004,0,9};
    submit(&m,&r,mem_fault,13);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_MEMORY && r.rptr==20 && d.stopped);
    assert(m.bytes[0x2000]==1 && m.bytes[0x2004]==0 && m.bytes[0x3000]==20);
    /* NOP opcode with reserved header bits is not accepted as padding. */
    d=init(&m);r=(struct amd_sdma_ring){0x1000,256,0,4,0x3000,true};
    const uint32_t reserved[]={0x40000000};submit(&m,&r,reserved,1);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_UNSUPPORTED && r.rptr==0);
    /* Original driver's eight-dword IB-test body, invoked from a ring at byte 8. */
    const uint32_t ib_body[]={2,0x2000,0,0,0xdeadbeef,0,0,0};
    const uint32_t indirect[]={4,0x2800,0,8,0,0,5,0x2004,0,0x12345678};
    d=init(&m);r=(struct amd_sdma_ring){0x1000,256,8,48,0x3000,true};
    for(unsigned i=0;i<8;i++)put32(m.bytes+0x2800+4*i,ib_body[i]);
    submit(&m,&r,indirect,10);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_OK && r.rptr==48);
    assert(m.bytes[0x2000]==0xef && m.bytes[0x2003]==0xde && m.bytes[0x2004]==0x78);
    assert(m.bytes[0x3000]==48);
    /* IB failure preserves its writes, but does not complete the outer packet. */
    d=init(&m);r.rptr=8;
    for(unsigned i=0;i<8;i++)put32(m.bytes+0x2800+4*i,ib_body[i]);
    put32(m.bytes+0x2814,6);submit(&m,&r,indirect,10);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_UNSUPPORTED && r.rptr==8 && d.stopped);
    assert(m.bytes[0x2000]==0xef && m.bytes[0x2004]==0 && m.bytes[0x3000]==0);
    /* IB fetch failure also leaves a following fence untouched. */
    d=init(&m);r.rptr=8;submit(&m,&r,indirect,10);m.fail_read_number=2;
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_MEMORY && r.rptr==8 && m.writes==0);
    /* Reject self-reference instead of recursing forever. */
    d=init(&m);r.rptr=8;submit(&m,&r,indirect,10);
    for(unsigned i=0;i<6;i++)put32(m.bytes+0x2800+4*i,indirect[i]);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_UNSUPPORTED && r.rptr==8 && m.writes==0);
    /* Buffer self-modification is unsupported, not executed from stale bytes. */
    d=init(&m);r.rptr=8;submit(&m,&r,indirect,10);
    for(unsigned i=0;i<8;i++)put32(m.bytes+0x2800+4*i,ib_body[i]);
    put32(m.bytes+0x2804,0x2800);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_MEMORY && r.rptr==8 && m.writes==0);
    /* Malformed/unsupported descriptor fields must fail before fetching the IB. */
    const struct { unsigned word; uint32_t value; enum amd_sdma_status want; } invalid_ib[]={
        {0,0x10004,AMD_SDMA_UNSUPPORTED},{1,0x2804,AMD_SDMA_RANGE},
        {3,0,AMD_SDMA_UNSUPPORTED},{3,0x100000,AMD_SDMA_UNSUPPORTED},
        {4,1,AMD_SDMA_UNSUPPORTED},{5,1,AMD_SDMA_UNSUPPORTED}
    };
    for(unsigned i=0;i<sizeof invalid_ib/sizeof *invalid_ib;i++) {
        d=init(&m);r.rptr=8;submit(&m,&r,indirect,10);
        put32(m.bytes+0x1008+4*invalid_ib[i].word,invalid_ib[i].value);
        assert(amd_sdma_ring_run(&d,&r)==invalid_ib[i].want && r.rptr==8 && m.reads==1 && m.writes==0);
    }
    d=init(&m);r.rptr=0;r.wptr=40;submit(&m,&r,indirect,10);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_RANGE && r.rptr==0 && m.reads==1);
    d=init(&m);r.rptr=8;r.wptr=28;submit(&m,&r,indirect,5);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_TRUNCATED && r.rptr==8 && m.reads==1);
    /* Fetch the full IB across pages before executing any of its commands. */
    const uint32_t cross_ib[]={4,0x1fe0,0,16,0,0,5,0x2804,0,0x12345678};
    for(unsigned fail=0;fail<2;fail++) {
        d=init(&m);r.rptr=8;r.wptr=48;submit(&m,&r,cross_ib,10);
        for(unsigned i=0;i<8;i++)put32(m.bytes+0x1fe0+4*i,ib_body[i]);
        put32(m.bytes+0x1fe4,0x2800);
        if(fail)m.fail_read_number=3;
        assert(amd_sdma_ring_run(&d,&r)==(fail?AMD_SDMA_MEMORY:AMD_SDMA_OK));
        assert(r.rptr==(fail?8:48));
        assert(m.bytes[0x2800]==(fail?0:0xef) && m.bytes[0x2804]==(fail?0:0x78));
        if(fail)assert(m.writes==0);
    }
    d=init(&m);r.rptr=8;r.wptr=48;submit(&m,&r,cross_ib,10);
    put32(m.bytes+0x100c,0xffffffe0);put32(m.bytes+0x1010,0xffffffff);
    assert(amd_sdma_ring_run(&d,&r)==AMD_SDMA_RANGE && r.rptr==8 && m.reads==1);
    puts("AMD SDMA ring consumption tests passed");return 0;
}
