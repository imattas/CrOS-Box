#include "amd_gpu_mmhub.h"
#include "amd_gpu_regs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct table { uint64_t base,last;uint8_t pte[8];unsigned reads;bool system,snooped; };
static bool read_table(void *ctx,uint64_t a,bool system,bool snooped,uint8_t out[8]) {
    struct table *t=ctx;t->reads++;t->last=a;
    t->system=system;t->snooped=snooped;
    if(a<t->base || a-t->base>16)return false;
    memcpy(out,t->pte,8);return true;
}
int main(void) {
    struct table t={.base=0x1000,.pte={0x61,0x70}};
    struct amd_gpu_mmhub h;assert(amd_gpu_mmhub_init(&h,&t,read_table));
    struct amd_gpu_regs r;assert(amd_gpu_regs_init(&r,0x80000,&h,amd_gpu_mmhub_read,amd_gpu_mmhub_write));
    uint32_t value=99;struct amd_gpu_gart_translation tr={0},saved=tr;
    assert(!amd_gpu_regs_read(&r,0x69b00,4,&value) && value==99);
    assert(amd_gpu_mmhub_translate(&h,0x80000000,4,AMD_GART_READ,&tr)==AMD_GART_CONFIG && !t.reads);
    const uint32_t addresses[]={0x69b00,0x69cac,0x69cb0,0x69d2c,0x69d30,0x69dac,0x69db0};
    const uint32_t values[]={1,0x1001,0,0x80000,0,0x80002,0};
    for(unsigned i=0;i<7;i++) {
        assert(amd_gpu_regs_write(&r,addresses[i],4,values[i]));
        if(i<6)assert(amd_gpu_mmhub_translate(&h,0x80000000,4,AMD_GART_READ,&tr)==AMD_GART_CONFIG);
    }
    assert(!memcmp(&tr,&saved,sizeof tr));
    assert(amd_gpu_mmhub_translate(&h,0x80002004,4,AMD_GART_WRITE,&tr)==AMD_GART_OK);
    assert(tr.physical==0x7004 && t.last==0x1010);
    assert(amd_gpu_mmhub_translate(&h,0x80002fff,1,AMD_GART_READ,&tr)==AMD_GART_OK);
    unsigned reads=t.reads;
    assert(amd_gpu_mmhub_translate(&h,0x80003000,1,AMD_GART_READ,&tr)==AMD_GART_RANGE && t.reads==reads);
    assert(amd_gpu_regs_write(&r,0x69b00,4,0));
    assert(amd_gpu_mmhub_translate(&h,0x80000000,4,AMD_GART_READ,&tr)==AMD_GART_CONFIG && t.reads==reads);
    assert(amd_gpu_regs_write(&r,0x69b00,4,1));
    struct amd_gpu_mmhub before=h;
    assert(!amd_gpu_regs_write(&r,0x69b00,4,3)); /* multilevel */
    assert(!amd_gpu_regs_write(&r,0x69b00,4,0x81)); /* fault retry */
    assert(!amd_gpu_regs_write(&r,0x69cac,4,0x1009)); /* encrypted root */
    assert(!amd_gpu_regs_write(&r,0x69cac,4,0x1041)); /* outside 4KiB root subset */
    assert(!amd_gpu_regs_write(&r,0x69cb0,4,0x10000));
    assert(!amd_gpu_regs_write(&r,0x69d30,4,16));
    assert(!amd_gpu_regs_write(&r,0x69db0,4,16));
    assert(!amd_gpu_regs_write(&r,0x69b04,4,1)); /* other context */
    assert(!amd_gpu_regs_write(&r,0x69b00,2,1));
    assert(!memcmp(&h,&before,sizeof h));
    /* Invalid root cannot cause a table read; output remains unchanged. */
    assert(amd_gpu_regs_write(&r,0x69cac,4,0x1000));saved=tr;
    assert(amd_gpu_mmhub_translate(&h,0x80000000,4,AMD_GART_READ,&tr)==AMD_GART_INVALID);
    assert(t.reads==reads && !memcmp(&tr,&saved,sizeof tr));
    assert(amd_gpu_regs_write(&r,0x38,4,0x69cac));
    assert(amd_gpu_regs_write(&r,0x3c,4,0x2001));t.base=0x2000;
    assert(amd_gpu_regs_read(&r,0x69cac,4,&value) && value==0x2001);
    assert(amd_gpu_mmhub_translate(&h,0x80000000,4,AMD_GART_READ,&tr)==AMD_GART_OK && t.last==0x2000);
    assert(amd_gpu_regs_write(&r,0x69cb0,4,1));t.base=UINT64_C(0x100002000);
    assert(amd_gpu_mmhub_translate(&h,0x80000000,4,AMD_GART_READ,&tr)==AMD_GART_OK && t.last==t.base);
    assert(amd_gpu_regs_write(&r,0x69cb0,4,0));t.base=0x2000;
    t.pte[0]=0x21;
    assert(amd_gpu_mmhub_translate(&h,0x80000000,4,AMD_GART_WRITE,&tr)==AMD_GART_PERMISSION);
    assert(amd_gpu_regs_write(&r,0x69dac,4,0x7ffff));
    assert(amd_gpu_mmhub_translate(&h,0x80000000,4,AMD_GART_READ,&tr)==AMD_GART_CONFIG);
    /* 48-bit inclusive end must not wrap when converted to byte length. */
    assert(amd_gpu_regs_write(&r,0x69d2c,4,0xffffffff));
    assert(amd_gpu_regs_write(&r,0x69d30,4,15));
    assert(amd_gpu_regs_write(&r,0x69dac,4,0xffffffff));
    assert(amd_gpu_regs_write(&r,0x69db0,4,15));
    assert(amd_gpu_mmhub_translate(&h,UINT64_C(0xffffffffffff),1,AMD_GART_READ,&tr)==AMD_GART_OK && t.last==0x2000);
    for(unsigned flags=1;flags<8;flags+=2) {
        assert(amd_gpu_regs_write(&r,0x69cac,4,0x2000|flags));
        assert(amd_gpu_mmhub_translate(&h,UINT64_C(0xffffffffffff),1,AMD_GART_READ,&tr)==AMD_GART_OK);
        assert(t.system==((flags&2)!=0) && t.snooped==((flags&4)!=0));
    }
    puts("AMD MMHUB VMID0 register tests passed");return 0;
}
