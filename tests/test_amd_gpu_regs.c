#include "amd_gpu_regs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Test backend: one synthetic writable register and one read-only sample.
 * Values are fixtures, not an asserted Gumboz silicon profile. */
struct bank { uint32_t scratch; unsigned reads,writes; };
static bool read_reg(void *ctx,uint32_t address,uint32_t *value) {
    struct bank *b=ctx;
    if(address==0x34bc){*value=0x0a0015d8;b->reads++;return true;}
    if(address==0x50000){*value=b->scratch;b->reads++;return true;}
    if(address==0x90000){*value=0xfedcba98;b->reads++;return true;}
    *value=0; /* A failing callback must not leak a partial output to the caller. */
    return false;
}
static bool write_reg(void *ctx,uint32_t address,uint32_t value) {
    struct bank *b=ctx;
    if(address!=0x50000)return false;
    b->scratch=value;b->writes++;return true;
}
int main(void) {
    struct bank b={0};struct amd_gpu_regs g;
    assert(amd_gpu_regs_init(&g,0x80000,&b,read_reg,write_reg));
    uint32_t v=77;
    assert(!amd_gpu_regs_read(&g,0x38,4,&v) && v==77);
    assert(!amd_gpu_regs_read(&g,0x3c,4,&v) && v==77);
    assert(amd_gpu_regs_read(&g,0x34bc,4,&v) && v==0x0a0015d8);
    assert(amd_gpu_regs_write(&g,0x38,4,0x34bc));
    assert(amd_gpu_regs_read(&g,0x38,4,&v) && v==0x34bc);
    assert(amd_gpu_regs_read(&g,0x3c,4,&v) && v==0x0a0015d8);
    assert(!amd_gpu_regs_write(&g,0x3c,4,0)); /* Read-only backend. */
    assert(amd_gpu_regs_write(&g,0x38,4,0x50000));
    assert(amd_gpu_regs_write(&g,0x3c,4,0x12345678));
    assert(amd_gpu_regs_read(&g,0x50000,4,&v) && v==0x12345678);
    assert(amd_gpu_regs_write(&g,0x50000,4,0x87654321));
    assert(amd_gpu_regs_read(&g,0x3c,4,&v) && v==0x87654321);
    assert(!amd_gpu_regs_read(&g,0x90000,4,&v));
    assert(amd_gpu_regs_write(&g,0x38,4,0x90000));
    assert(amd_gpu_regs_read(&g,0x3c,4,&v) && v==0xfedcba98);
    struct amd_gpu_regs saved=g;struct bank old=b;
    for(unsigned width=0;width<=8;width++)if(width!=4) {
        v=77;assert(!amd_gpu_regs_read(&g,0x3c,width,&v) && v==77);
        assert(!amd_gpu_regs_write(&g,0x38,width,0));
    }
    assert(!amd_gpu_regs_write(&g,0x38,4,0x34bd));
    assert(!amd_gpu_regs_write(&g,0x39,4,0));
    assert(!amd_gpu_regs_write(&g,0x80000,4,0));
    assert(!amd_gpu_regs_read(&g,0x3c,4,NULL));
    assert(!amd_gpu_regs_read(NULL,0x3c,4,&v));
    assert(!amd_gpu_regs_write(NULL,0x38,4,0));
    assert(!memcmp(&g,&saved,sizeof g) && !memcmp(&b,&old,sizeof b));
    assert(amd_gpu_regs_write(&g,0x38,4,0xdead0000));
    v=77;assert(!amd_gpu_regs_read(&g,0x3c,4,&v) && v==77);
    assert(!amd_gpu_regs_write(&g,0x3c,4,42));
    assert(!memcmp(&b,&old,sizeof b));
    for(uint32_t self=0x38;self<=0x3c;self+=4) {
        assert(amd_gpu_regs_write(&g,0x38,4,self));
        v=77;assert(!amd_gpu_regs_read(&g,0x3c,4,&v) && v==77);
        assert(!amd_gpu_regs_write(&g,0x3c,4,1));
    }
    saved=g;
    assert(!amd_gpu_regs_init(&g,0x3c,&b,read_reg,write_reg));
    assert(!amd_gpu_regs_init(&g,0x80001,&b,read_reg,write_reg));
    assert(!amd_gpu_regs_init(&g,0x80000,&b,NULL,write_reg));
    assert(!memcmp(&g,&saved,sizeof g));
    amd_gpu_regs_reset(&g);
    assert(!amd_gpu_regs_read(&g,0x3c,4,&v));
    assert(b.scratch==old.scratch); /* Backend reset belongs to device lifecycle. */
    /* Original ATOM commands use MM_INDEX/MM_DATA, independently of INDEX2. */
    v=77;assert(!amd_gpu_regs_read(&g,0,4,&v) && v==77);
    assert(!amd_gpu_regs_read(&g,4,4,&v) && v==77);
    assert(amd_gpu_regs_write(&g,0,4,0x50000));
    assert(amd_gpu_regs_write(&g,4,4,0x13579bdf));
    assert(amd_gpu_regs_read(&g,0x50000,4,&v) && v==0x13579bdf);
    assert(amd_gpu_regs_write(&g,0x38,4,0x90000));
    assert(amd_gpu_regs_read(&g,0,4,&v) && v==0x50000);
    assert(amd_gpu_regs_read(&g,4,4,&v) && v==0x13579bdf);
    assert(amd_gpu_regs_read(&g,0x3c,4,&v) && v==0xfedcba98);
    saved=g;old=b;
    assert(!amd_gpu_regs_write(&g,0,4,0x80050000)); /* MM_APER mode unsupported. */
    assert(!amd_gpu_regs_write(&g,0,4,0x50001));
    assert(!amd_gpu_regs_write(&g,0,2,0x50000));
    v=77;assert(!amd_gpu_regs_read(&g,4,8,&v) && v==77);
    assert(!memcmp(&g,&saved,sizeof g) && !memcmp(&b,&old,sizeof b));
    assert(amd_gpu_regs_write(&g,0,4,0x70000));
    assert(!amd_gpu_regs_read(&g,4,4,&v) && v==77);
    assert(!amd_gpu_regs_write(&g,4,4,42));
    const uint32_t ports[]={0,4,0x38,0x3c};
    for(unsigned i=0;i<4;i++)for(unsigned pair=0;pair<2;pair++) {
        uint32_t index=pair?0x38:0;
        assert(amd_gpu_regs_write(&g,index,4,ports[i]));
        v=77;assert(!amd_gpu_regs_read(&g,index+4,4,&v) && v==77);
        assert(!amd_gpu_regs_write(&g,index+4,4,42));
    }
    assert(!memcmp(&b,&old,sizeof b));
    amd_gpu_regs_reset(&g);
    for(unsigned i=0;i<4;i++) {
        v=77;assert(!amd_gpu_regs_read(&g,ports[i],4,&v) && v==77);
    }
    puts("AMD GPU register access tests passed");return 0;
}
