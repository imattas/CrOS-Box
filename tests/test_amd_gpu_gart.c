#include "amd_gpu_gart.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct table { uint8_t bytes[16]; unsigned reads; bool fail; };
static bool read_table(void *ctx,uint64_t address,uint8_t out[8]) {
    struct table *t=ctx;t->reads++;
    if(t->fail || address<0x2000 || address>0x2008)return false;
    memcpy(out,t->bytes+(size_t)(address-0x2000),8);return true;
}
static void entry(struct table *t,unsigned index,uint64_t value) {
    for(unsigned i=0;i<8;i++)t->bytes[index*8+i]=(uint8_t)(value>>(8*i));
}
static bool read_last_entry(void *ctx,uint64_t address,uint8_t out[8]) {
    *(uint64_t *)ctx=address;
    const uint8_t bytes[8]={0x21,0x30,0x12,0,0,0,0,0};
    memcpy(out,bytes,8);return true;
}
int main(void) {
    struct table t={0};
    struct amd_gpu_gart g={0x80000000,8192,0x2000,&t,read_table};
    struct amd_gpu_gart_translation out={0};
    /* Independent literal: system+snooped+valid+read, physical page 0x12345000. */
    entry(&t,0,0x12345027);
    assert(amd_gpu_gart_translate(&g,0x80000345,4,AMD_GART_READ,&out)==AMD_GART_OK);
    assert(out.physical==0x12345345 && out.contiguous==0xcbb);
    assert(out.system && out.snooped && out.memory_type==0);
    struct amd_gpu_gart_translation saved=out;
    assert(amd_gpu_gart_translate(&g,0x80000345,4,AMD_GART_WRITE,&out)==AMD_GART_PERMISSION);
    assert(!memcmp(&out,&saved,sizeof out));
    assert(amd_gpu_gart_translate(&g,0x80000345,4,AMD_GART_EXEC,&out)==AMD_GART_PERMISSION);
    entry(&t,0,0x12345051); /* write/execute, no read */
    assert(amd_gpu_gart_translate(&g,g.start,1,6,&out)==AMD_GART_OK);
    saved=out;
    assert(amd_gpu_gart_translate(&g,g.start,1,1,&out)==AMD_GART_PERMISSION);
    assert(amd_gpu_gart_translate(&g,g.start,1,3,&out)==AMD_GART_PERMISSION);
    assert(!memcmp(&out,&saved,sizeof out));
    /* Second entry: local memory, all permissions, GFX9 memory type 3. */
    entry(&t,1,UINT64_C(0x06000000abcde071));
    assert(amd_gpu_gart_translate(&g,0x80001fff,1,7,&out)==AMD_GART_OK);
    assert(out.physical==0xabcdefff && out.contiguous==1);
    assert(!out.system && !out.snooped && out.memory_type==3);
    /* A changed backing entry must be re-read; no invented TLB caching. */
    entry(&t,0,UINT64_C(0x0000ffffabcd0071));
    assert(amd_gpu_gart_translate(&g,0x80000000,4096,7,&out)==AMD_GART_OK);
    assert(out.physical==UINT64_C(0xffffabcd0000) && out.contiguous==4096);
    saved=out;
    entry(&t,0,0x12345026);
    assert(amd_gpu_gart_translate(&g,g.start,1,1,&out)==AMD_GART_INVALID);
    const uint64_t unsupported[]={8,128,UINT64_C(1)<<48,UINT64_C(1)<<51,
        UINT64_C(1)<<54,UINT64_C(1)<<55,UINT64_C(1)<<56,UINT64_C(1)<<59};
    for(unsigned i=0;i<sizeof unsupported/sizeof *unsupported;i++) {
        entry(&t,0,0x12345071|unsupported[i]);
        assert(amd_gpu_gart_translate(&g,g.start,1,1,&out)==AMD_GART_UNSUPPORTED);
    }
    t.fail=true;
    assert(amd_gpu_gart_translate(&g,g.start,1,1,&out)==AMD_GART_TABLE_READ);
    t.fail=false;
    unsigned reads=t.reads;
    assert(amd_gpu_gart_translate(&g,g.start-1,1,1,&out)==AMD_GART_RANGE);
    assert(amd_gpu_gart_translate(&g,g.start+8192,1,1,&out)==AMD_GART_RANGE);
    assert(amd_gpu_gart_translate(&g,g.start+4095,2,1,&out)==AMD_GART_RANGE);
    assert(amd_gpu_gart_translate(&g,UINT64_MAX,2,1,&out)==AMD_GART_RANGE);
    assert(amd_gpu_gart_translate(&g,g.start,0,1,&out)==AMD_GART_RANGE);
    assert(amd_gpu_gart_translate(&g,g.start,SIZE_MAX,1,&out)==AMD_GART_RANGE);
    assert(amd_gpu_gart_translate(&g,g.start,1,0,&out)==AMD_GART_CONFIG);
    assert(amd_gpu_gart_translate(&g,g.start,1,8,&out)==AMD_GART_CONFIG);
    assert(amd_gpu_gart_translate(NULL,g.start,1,1,&out)==AMD_GART_CONFIG);
    assert(amd_gpu_gart_translate(&g,g.start,1,1,NULL)==AMD_GART_CONFIG);
    struct amd_gpu_gart bad=g;
    bad.table++;
    assert(amd_gpu_gart_translate(&bad,g.start,1,1,&out)==AMD_GART_CONFIG);
    bad=g;bad.start++;
    assert(amd_gpu_gart_translate(&bad,g.start,1,1,&out)==AMD_GART_CONFIG);
    bad=g;bad.bytes=0;
    assert(amd_gpu_gart_translate(&bad,g.start,1,1,&out)==AMD_GART_CONFIG);
    bad=g;bad.bytes=8191;
    assert(amd_gpu_gart_translate(&bad,g.start,1,1,&out)==AMD_GART_CONFIG);
    bad=g;bad.read_table=NULL;
    assert(amd_gpu_gart_translate(&bad,g.start,1,1,&out)==AMD_GART_CONFIG);
    bad=g;bad.start=UINT64_C(0xfffffffff000);
    assert(amd_gpu_gart_translate(&bad,bad.start,1,1,&out)==AMD_GART_CONFIG);
    bad=g;bad.table=UINT64_C(0xfffffffff000);bad.bytes=4096*513;
    assert(amd_gpu_gart_translate(&bad,g.start,1,1,&out)==AMD_GART_CONFIG);
    assert(t.reads==reads && !memcmp(&out,&saved,sizeof out));
    /* Exact exclusive 48-bit boundary is valid for aperture and table. */
    uint64_t observed=0;
    struct amd_gpu_gart edge={UINT64_C(0xffffffe00000),4096*512,
        UINT64_C(0xfffffffff000),&observed,read_last_entry};
    assert(amd_gpu_gart_translate(&edge,UINT64_C(0xffffffffffff),1,1,&out)==AMD_GART_OK);
    assert(observed==UINT64_C(0xfffffffffff8));
    assert(out.physical==0x123fff && out.contiguous==1);
    puts("AMD GPU GART translation tests passed");return 0;
}
