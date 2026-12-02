#include "amd_sdma.h"
#include "amd_gpu_gart.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct memory { uint8_t data[16384],pt[32]; struct amd_gpu_gart gart; unsigned reads,writes;
    uint32_t register_address,register_value;unsigned register_writes;bool reject_register; };
static bool write_register(void *ctx,uint32_t a,uint32_t v) {
    struct memory *m=ctx;
    if(m->reject_register)return false;
    m->register_address=a;m->register_value=v;m->register_writes++;return true;
}
static void put32(uint8_t *p,uint32_t v) { for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8)); }
static bool table_read(void *ctx,uint64_t a,uint8_t out[8]) {
    struct memory *m=ctx;if(a<0x10000 || a>0x10018)return false;
    memcpy(out,m->pt+(size_t)(a-0x10000),8);return true;
}
static bool generated_table_read(void *ctx,uint64_t a,uint8_t out[8]) {
    struct memory *m=ctx;
    if(a>sizeof m->data-8)return false;
    memcpy(out,m->data+(size_t)a,8);return true;
}
static bool mapping(struct memory *m,uint64_t a,size_t n,unsigned access,uint64_t *pa) {
    struct amd_gpu_gart_translation tr;
    if(amd_gpu_gart_translate(&m->gart,a,n,access,&tr)!=AMD_GART_OK ||
       tr.system || tr.snooped || tr.memory_type ||
       tr.physical>=sizeof m->data || n>sizeof m->data-tr.physical)return false;
    *pa=tr.physical;return true;
}
static bool read_mem(void *ctx,uint64_t a,void *out,size_t n) {
    struct memory *m=ctx;uint64_t pa;m->reads++;
    if(!mapping(m,a,n,AMD_GART_READ,&pa))return false;
    memcpy(out,m->data+(size_t)pa,n);return true;
}
static bool write_mem(void *ctx,uint64_t a,const void *in,size_t n) {
    struct memory *m=ctx;uint64_t pa;m->writes++;
    if(!mapping(m,a,n,AMD_GART_WRITE,&pa))return false;
    memcpy(m->data+(size_t)pa,in,n);return true;
}
static struct amd_sdma init(struct memory *m) {
    memset(m,0,sizeof *m);
    m->gart=(struct amd_gpu_gart){0x80000000,16384,0x10000,m,table_read};
    for(unsigned i=0;i<4;i++)put32(m->pt+8*i,i*4096+0x61);
    return (struct amd_sdma){.context=m,.read=read_mem,.write=write_mem};
}
static void words(uint8_t *p,const uint32_t *v,size_t n) {
    for(size_t i=0;i<n;i++)put32(p+4*i,v[i]);
}
int main(void) {
    struct memory m;struct amd_sdma d=init(&m);size_t done=99;
    uint8_t packets[128]={0};
    /* Driver ring-test layout, followed by an ordinary fence write. */
    const uint32_t write_fence[]={2,0x80000010,0,0,0xdeadbeef,5,0x80000020,0,0x12345678};
    words(packets,write_fence,9);
    assert(amd_sdma_execute(&d,packets,36,&done)==AMD_SDMA_OK && done==36);
    const uint8_t expected[]={0xef,0xbe,0xad,0xde};
    assert(!memcmp(m.data+16,expected,4) && m.data[32]==0x78 && m.data[35]==0x12);
    /* A rejected middle packet preserves the executed prefix, not later work. */
    d=init(&m);put32(packets+20,6);
    assert(amd_sdma_execute(&d,packets,36,&done)==AMD_SDMA_UNSUPPORTED && done==20);
    assert(!memcmp(m.data+16,expected,4) && m.data[32]==0);
    /* Byte-granular copy spanning unequal source/destination page edges. */
    d=init(&m);for(unsigned i=0;i<31;i++)m.data[4090+i]=(uint8_t)(0x80+i);
    const uint32_t copy_fence[]={1,30,0,0x80000ffa,0,0x80002ff3,0,5,0x80000020,0,7};
    words(packets,copy_fence,11);
    assert(amd_sdma_execute(&d,packets,44,&done)==AMD_SDMA_OK && done==44);
    assert(!memcmp(m.data+4090,m.data+12275,31) && m.data[32]==7);
    /* Source permission fault must leave destination and later fence untouched. */
    d=init(&m);put32(m.pt+8,0x1041);m.data[32]=0xaa;
    assert(amd_sdma_execute(&d,packets,44,&done)==AMD_SDMA_MEMORY && done==0);
    assert(m.writes==0 && m.data[32]==0xaa && d.stopped);
    assert(amd_sdma_execute(&d,packets+28,16,&done)==AMD_SDMA_STOPPED && done==0);
    /* A late destination fault preserves actual prior writes, never the fence. */
    d=init(&m);for(unsigned i=0;i<31;i++)m.data[4090+i]=(uint8_t)(i+1);
    put32(m.pt+24,0x3021);m.data[32]=0xaa;
    assert(amd_sdma_execute(&d,packets,44,&done)==AMD_SDMA_MEMORY && done==0);
    assert(!memcmp(m.data+4090,m.data+12275,13) && m.data[12288]==0 && m.data[32]==0xaa);
    /* Packet truncation and unsupported flags must have no memory effects. */
    for(size_t n=0;n<28;n++) {
        d=init(&m);
        assert(amd_sdma_execute(&d,packets,n,&done)==(n?AMD_SDMA_TRUNCATED:AMD_SDMA_OK));
        assert(done==0 && m.reads==0 && m.writes==0);
    }
    const uint32_t bad_headers[]={0x40001,0x101,6,0x10002,0x10005};
    for(unsigned i=0;i<sizeof bad_headers/sizeof *bad_headers;i++) {
        d=init(&m);put32(packets,bad_headers[i]);
        assert(amd_sdma_execute(&d,packets,44,&done)==AMD_SDMA_UNSUPPORTED && done==0);
        assert(m.reads==0 && m.writes==0);
    }
    d=init(&m);words(packets,copy_fence,11);put32(packets+4,0x400000);
    assert(amd_sdma_execute(&d,packets,44,&done)==AMD_SDMA_UNSUPPORTED);
    d=init(&m);words(packets,copy_fence,11);put32(packets+8,0x10000);
    assert(amd_sdma_execute(&d,packets,44,&done)==AMD_SDMA_UNSUPPORTED);
    d=init(&m);words(packets,copy_fence,11);put32(packets+20,0x80000ffb);
    assert(amd_sdma_execute(&d,packets,44,&done)==AMD_SDMA_UNSUPPORTED);
    d=init(&m);words(packets,copy_fence,11);put32(packets+12,0xfffffff0);put32(packets+16,0xffffffff);
    assert(amd_sdma_execute(&d,packets,44,&done)==AMD_SDMA_RANGE);
    /* Immediate write count is dwords minus one, including across a page. */
    const uint32_t two_words[]={2,0x80000ffc,0,1,0x01234567,0x89abcdef};
    d=init(&m);words(packets,two_words,6);
    assert(amd_sdma_execute(&d,packets,24,&done)==AMD_SDMA_OK && done==24);
    const uint8_t pair[]={0x67,0x45,0x23,1,0xef,0xcd,0xab,0x89};
    assert(!memcmp(m.data+4092,pair,8));
    d=init(&m);assert(amd_sdma_execute(&d,packets,23,&done)==AMD_SDMA_TRUNCATED);
    assert(m.writes==0);
    d=init(&m);put32(packets+4,0x80000001);
    assert(amd_sdma_execute(&d,packets,24,&done)==AMD_SDMA_RANGE);
    d=init(&m);words(packets,two_words,6);put32(packets+12,0x100000);
    assert(amd_sdma_execute(&d,packets,24,&done)==AMD_SDMA_UNSUPPORTED && m.writes==0);
    d=init(&m);words(packets,write_fence+5,4);put32(packets+4,0x80000021);
    assert(amd_sdma_execute(&d,packets,16,&done)==AMD_SDMA_RANGE && m.writes==0);
    d=init(&m);words(packets,write_fence+5,4);put32(m.pt,0x21);
    assert(amd_sdma_execute(&d,packets,16,&done)==AMD_SDMA_MEMORY && done==0 && m.data[32]==0);
    d=init(&m);
    assert(amd_sdma_execute(&d,NULL,0,&done)==AMD_SDMA_OK && done==0);
    assert(amd_sdma_execute(&d,NULL,4,&done)==AMD_SDMA_CONFIG && d.stopped);
    d=init(&m);
    assert(amd_sdma_execute(&d,packets,16,NULL)==AMD_SDMA_CONFIG && d.stopped);
    assert(amd_sdma_execute(NULL,packets,24,&done)==AMD_SDMA_CONFIG);
    d=init(&m);d.write=NULL;
    assert(amd_sdma_execute(&d,packets,24,&done)==AMD_SDMA_CONFIG && d.stopped);
    /* Generate two PTEs in actual GPU memory, then translate with that table. */
    const uint32_t ptes[]={12,0x80001000,0,0x61,0,0x2000,0,0x1000,0,1,
                          5,0x80000020,0,7};
    d=init(&m);words(packets,ptes,14);
    assert(amd_sdma_execute(&d,packets,56,&done)==AMD_SDMA_OK && done==56);
    const uint8_t pte_bytes[]={0x61,0x20,0,0,0,0,0,0,0x61,0x30,0,0,0,0,0,0};
    assert(!memcmp(m.data+4096,pte_bytes,16) && m.data[32]==7);
    struct amd_gpu_gart generated={0x90000000,8192,4096,&m,generated_table_read};
    struct amd_gpu_gart_translation tr;
    assert(amd_gpu_gart_translate(&generated,0x90000004,4,3,&tr)==AMD_GART_OK && tr.physical==0x2004);
    assert(amd_gpu_gart_translate(&generated,0x90001008,8,3,&tr)==AMD_GART_OK && tr.physical==0x3008);
    assert(amd_gpu_gart_translate(&generated,0x90001008,8,4,&tr)==AMD_GART_PERMISSION);
    /* The mask is ORed independently after each increment, not accumulated. */
    d=init(&m);words(packets,ptes,14);put32(packets+12,0x1000);put32(packets+20,0x1000);put32(packets+36,2);
    assert(amd_sdma_execute(&d,packets,40,&done)==AMD_SDMA_OK);
    assert(m.data[4097]==0x10 && m.data[4105]==0x30 && m.data[4113]==0x30);
    /* Value arithmetic preserves high bits and wraps modulo 64 bits. */
    d=init(&m);words(packets,ptes,14);put32(packets+20,0xfffff000);put32(packets+24,0xffffffff);
    assert(amd_sdma_execute(&d,packets,40,&done)==AMD_SDMA_OK);
    const uint8_t wrap[]={0x61,0xf0,0xff,0xff,0xff,0xff,0xff,0xff,0x61,0,0,0,0,0,0,0};
    assert(!memcmp(m.data+4096,wrap,16));
    /* Mask and increment both retain their upper 32 bits. */
    d=init(&m);words(packets,ptes,14);put32(packets+16,0x80000000);put32(packets+32,1);
    assert(amd_sdma_execute(&d,packets,40,&done)==AMD_SDMA_OK);
    const uint8_t high[]={0x61,0x20,0,0,0,0,0,0x80,0x61,0x30,0,0,1,0,0,0x80};
    assert(!memcmp(m.data+4096,high,16));
    /* Destination failure after the first PTE must suppress the later fence. */
    d=init(&m);words(packets,ptes,14);put32(packets+4,0x80000ff8);put32(m.pt+8,0x1021);
    assert(amd_sdma_execute(&d,packets,56,&done)==AMD_SDMA_MEMORY && done==0 && d.stopped);
    assert(!memcmp(m.data+4088,pte_bytes,8) && m.data[4096]==0 && m.data[32]==0);
    for(size_t n=1;n<40;n++) {
        d=init(&m);words(packets,ptes,14);
        assert(amd_sdma_execute(&d,packets,n,&done)==AMD_SDMA_TRUNCATED && m.writes==0);
    }
    d=init(&m);words(packets,ptes,14);put32(packets+36,0x80000);
    assert(amd_sdma_execute(&d,packets,56,&done)==AMD_SDMA_UNSUPPORTED && m.writes==0);
    d=init(&m);words(packets,ptes,14);put32(packets+4,0x80001004);
    assert(amd_sdma_execute(&d,packets,56,&done)==AMD_SDMA_RANGE && m.writes==0);
    d=init(&m);words(packets,ptes,14);put32(packets+4,0xfffffff8);put32(packets+8,0xffffffff);
    assert(amd_sdma_execute(&d,packets,56,&done)==AMD_SDMA_RANGE && m.writes==0);
    d=init(&m);words(packets,ptes,14);put32(packets,0x10c);
    assert(amd_sdma_execute(&d,packets,56,&done)==AMD_SDMA_UNSUPPORTED && m.writes==0);
    /* Original driver byte fill, crossing a translated page, then a fence. */
    const uint32_t fill[]={11,0x80000ffd,0,0x123456ab,8,5,0x80000020,0,7};
    d=init(&m);words(packets,fill,9);
    assert(amd_sdma_execute(&d,packets,36,&done)==AMD_SDMA_OK && done==36);
    for(unsigned i=4093;i<4102;i++)assert(m.data[i]==0xab);
    assert(m.data[4092]==0 && m.data[4102]==0 && m.data[32]==7 && m.reads==0);
    /* OSS4 dword fill: low count bits ignored; repeat all four source bytes. */
    for(unsigned low=0;low<4;low++) {
        d=init(&m);words(packets,fill,9);put32(packets,0x8000000b);
        put32(packets+4,0x80000ffc);put32(packets+16,4+low);
        assert(amd_sdma_execute(&d,packets,36,&done)==AMD_SDMA_OK && done==36);
        const uint8_t pattern[]={0xab,0x56,0x34,0x12,0xab,0x56,0x34,0x12};
        assert(!memcmp(m.data+4092,pattern,8) && m.data[4091]==0 && m.data[4100]==0);
    }
    /* COUNT=0 still fills one byte. */
    d=init(&m);words(packets,fill,9);put32(packets+16,0);
    assert(amd_sdma_execute(&d,packets,20,&done)==AMD_SDMA_OK && done==20);
    assert(m.data[4093]==0xab && m.data[4094]==0);
    /* A later-page permission failure preserves the first write, not the fence. */
    d=init(&m);words(packets,fill,9);put32(m.pt+8,0x1021);
    assert(amd_sdma_execute(&d,packets,36,&done)==AMD_SDMA_MEMORY && done==0 && d.stopped);
    assert(m.data[4093]==0xab && m.data[4095]==0xab && m.data[4096]==0 && m.data[32]==0);
    assert(amd_sdma_execute(&d,packets+20,16,&done)==AMD_SDMA_STOPPED && m.data[32]==0);
    for(size_t n=1;n<20;n++) {
        d=init(&m);words(packets,fill,9);
        assert(amd_sdma_execute(&d,packets,n,&done)==AMD_SDMA_TRUNCATED && m.writes==0);
    }
    const uint32_t fill_flags[]={0x4000000b,0xc000000b,0x1000b,0x2000b,0x10b,0x4000b};
    for(unsigned i=0;i<sizeof fill_flags/sizeof *fill_flags;i++) {
        d=init(&m);words(packets,fill,9);put32(packets,fill_flags[i]);
        assert(amd_sdma_execute(&d,packets,36,&done)==AMD_SDMA_UNSUPPORTED && m.writes==0);
    }
    d=init(&m);words(packets,fill,9);put32(packets+16,0x400000);
    assert(amd_sdma_execute(&d,packets,36,&done)==AMD_SDMA_UNSUPPORTED && m.writes==0);
    d=init(&m);words(packets,fill,9);put32(packets,0x8000000b);
    assert(amd_sdma_execute(&d,packets,36,&done)==AMD_SDMA_RANGE && m.writes==0);
    d=init(&m);words(packets,fill,9);put32(packets+4,0xfffffffc);put32(packets+8,0xffffffff);
    assert(amd_sdma_execute(&d,packets,36,&done)==AMD_SDMA_RANGE && m.writes==0);
    const uint32_t srbm[]={0xf000000e,0x1a76b,0x80002,5,0x80000020,0,7};
    d=init(&m);words(packets,srbm,7);d.register_context=&m;d.write_register=write_register;
    assert(amd_sdma_execute(&d,packets,28,&done)==AMD_SDMA_OK && done==28);
    assert(m.register_address==0x69dac && m.register_value==0x80002 && m.register_writes==1 && m.data[32]==7);
    for(size_t n=1;n<12;n++) {
        d=init(&m);d.register_context=&m;d.write_register=write_register;
        assert(amd_sdma_execute(&d,packets,n,&done)==AMD_SDMA_TRUNCATED && !m.register_writes && !m.writes);
    }
    d=init(&m);assert(amd_sdma_execute(&d,packets,28,&done)==AMD_SDMA_UNSUPPORTED && !m.writes);
    d=init(&m);d.register_context=&m;d.write_register=write_register;m.reject_register=true;
    assert(amd_sdma_execute(&d,packets,28,&done)==AMD_SDMA_REGISTER && done==0 && d.stopped && !m.writes);
    const uint32_t bad_srbm[]={0xe,0x7000000e,0xf000010e,0xf001000e};
    for(unsigned i=0;i<4;i++) {
        d=init(&m);d.register_context=&m;d.write_register=write_register;put32(packets,bad_srbm[i]);
        assert(amd_sdma_execute(&d,packets,28,&done)==AMD_SDMA_UNSUPPORTED && !m.register_writes && !m.writes);
    }
    d=init(&m);d.register_context=&m;d.write_register=write_register;words(packets,srbm,7);put32(packets+4,0x40000);
    assert(amd_sdma_execute(&d,packets,28,&done)==AMD_SDMA_UNSUPPORTED && !m.register_writes);
    d=init(&m);d.register_context=&m;d.write_register=write_register;words(packets,srbm,7);put32(packets+4,0x3ffff);
    assert(amd_sdma_execute(&d,packets,28,&done)==AMD_SDMA_OK && m.register_address==0xffffc && m.data[32]==7);
    /* A root callback is not a grant of register-write privilege to an IB. */
    d=init(&m);d.register_context=&m;d.write_register=write_register;
    words(m.data+4096,srbm,7);
    const uint32_t indirect_srbm[]={0,0,4,0x80001000,0,7,0,0};words(packets,indirect_srbm,8);
    assert(amd_sdma_execute(&d,packets,32,&done)==AMD_SDMA_UNSUPPORTED && done==8 && !m.register_writes && !m.writes);
    puts("AMD SDMA packet execution tests passed");return 0;
}
