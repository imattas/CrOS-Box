#include "gen9_forcewake.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint32_t req[]={0xa278,0xa188,0xa270};
static const uint32_t ack[]={0xd84,0x130044,0xd88};
static void write_req(struct gen9_forcewake *f,unsigned d,uint32_t v) {
    assert(gen9_forcewake_access(f,req[d],4,true,&v));
}
static uint32_t read_ack(struct gen9_forcewake *f,unsigned d) {
    uint32_t v=0xdeadbeef;
    assert(gen9_forcewake_access(f,ack[d],4,false,&v));return v;
}
static void reject(struct gen9_forcewake *f,uint64_t o,unsigned n,bool w) {
    struct gen9_forcewake before=*f;uint32_t v=0xa5a5a5a5;
    assert(!gen9_forcewake_access(f,o,n,w,&v));
    assert(v==0xa5a5a5a5 && !memcmp(f,&before,sizeof before));
}
int main(void) {
    struct gen9_forcewake f;
    gen9_forcewake_init(&f,0x5aa5);
    for(unsigned d=0;d<3;d++) {
        uint32_t upper=d==GEN9_FW_GT?0x5aa50000:0;
        assert(read_ack(&f,d)==upper);
        write_req(&f,d,0x00010001);
        assert(f.request[d]==1 && read_ack(&f,d)==upper);
        assert(gen9_forcewake_ready(&f,d,true,false));
        assert(read_ack(&f,d)==(upper|1));
        /* Zero mask does nothing, fallback is independent of the kernel bit. */
        write_req(&f,d,0x0000ffff);
        assert(read_ack(&f,d)==(upper|1));
        write_req(&f,d,0x80008000);
        assert(read_ack(&f,d)==(upper|0x8001));
        write_req(&f,d,0x80000000);
        assert(read_ack(&f,d)==(upper|1));
        struct gen9_forcewake before=f;
        assert(!gen9_forcewake_ready(&f,d,false,true));
        assert(!memcmp(&f,&before,sizeof f));
        write_req(&f,d,0x00010000);
        assert(read_ack(&f,d)==upper && f.ready[d]);
        before=f;
        assert(!gen9_forcewake_ready(&f,d,false,false));
        assert(!memcmp(&f,&before,sizeof f));
        assert(gen9_forcewake_ready(&f,d,false,true));
        /* Clearing a request before readiness must not create a later ack. */
        write_req(&f,d,0x00010001);write_req(&f,d,0xffff0000);
        assert(gen9_forcewake_ready(&f,d,true,true));
        assert(read_ack(&f,d)==upper);
        for(unsigned other=0;other<3;other++)assert(f.request[other]==0);
        reject(&f,req[d],4,false);reject(&f,ack[d],4,true);
        for(unsigned n=0;n<=8;n++)if(n!=4) {
            reject(&f,req[d],n,true);reject(&f,ack[d],n,false);
        }
        reject(&f,req[d]+1,4,true);reject(&f,ack[d]+2,4,false);
    }
    reject(&f,0,4,false);reject(&f,0x130090,4,false);
    reject(&f,UINT64_MAX,4,true);
    /* Every low-half bit has its own high-half write enable. */
    for(unsigned d=0;d<3;d++)for(unsigned bit=0;bit<16;bit++) {
        uint32_t b=1u<<bit;
        write_req(&f,d,0xffff0000);
        write_req(&f,d,(b<<16)|0xffff);
        assert(f.request[d]==b && f.ack[d]==b);
        write_req(&f,d,((0xffff^b)<<16));
        assert(f.request[d]==b);
        write_req(&f,d,b<<16);
        assert(f.request[d]==0 && f.ack[d]==0);
    }
    struct gen9_forcewake before=f;
    assert(!gen9_forcewake_ready(&f,3,true,true));
    assert(!gen9_forcewake_ready(NULL,0,true,true));
    assert(!gen9_forcewake_access(&f,req[0],4,true,NULL));
    uint32_t v=1;assert(!gen9_forcewake_access(NULL,req[0],4,true,&v));
    assert(!gen9_forcewake_access(&f,ack[0],4,false,(uint32_t *)&f));
    assert(!memcmp(&f,&before,sizeof f));
    /* Malformed external state is rejected, not silently normalized. */
    f.ack[0]=1;
    reject(&f,ack[1],4,false);
    before=f;assert(!gen9_forcewake_ready(&f,0,true,true));
    assert(!memcmp(&f,&before,sizeof f));
    puts("Gen9 forcewake state transitions passed (internal component only)");
}
