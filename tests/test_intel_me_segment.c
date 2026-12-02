#include "intel_me_segment.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void put(struct intel_me_segment *m,unsigned off,unsigned width,uint32_t value){
    assert(intel_me_config(m,off,width,true,false,&value));
}
static uint32_t get(struct intel_me_segment *m,unsigned off){
    uint32_t value=0;assert(intel_me_config(m,off,4,false,false,&value));return value;
}
int main(void){
    struct intel_me_segment m;intel_me_uncore_reset(&m);uint64_t size=99;
    assert(get(&m,0x70)==0xfff00000 && get(&m,0x74)==0x7f);
    assert(get(&m,0x78)==0 && get(&m,0x7c)==0);
    assert(intel_me_stolen_size(&m,0x400000,&size) && size==0);
    put(&m,0x70,4,0x300000);put(&m,0x74,4,0);
    put(&m,0x7c,4,0x7f);put(&m,0x78,4,0xfff00800);
    assert(intel_me_stolen_size(&m,0x400000,&size) && size==0x100000);
    /* Mask comparison ignores the base's unmasked address bits. */
    put(&m,0x78,4,0xffe00800);
    assert(intel_me_stolen_size(&m,0x400000,&size) && size==0x200000);
    size=99;assert(!intel_me_stolen_size(&m,0x500000,&size) && size==99);
    put(&m,0x78,4,0xffd00800);size=99;
    assert(!intel_me_stolen_size(&m,0x400000,&size) && size==99);
    put(&m,0x78,4,0xffe00c00); /* Enable and lock both registers in one write. */
    struct intel_me_segment before=m;
    put(&m,0x70,4,0);put(&m,0x74,4,1);put(&m,0x78,4,0);put(&m,0x7c,4,0);
    put(&m,0x79,1,0);assert(!memcmp(&m,&before,sizeof m));
    assert(intel_me_stolen_size(&m,0x400000,&size) && size==0x200000);
    intel_me_uncore_reset(&m);
    put(&m,0x70,4,0xffffffff);put(&m,0x74,4,0xffffffff);
    assert(get(&m,0x70)==0xfff00000 && get(&m,0x74)==0x7f);
    uint32_t value=0;before=m;
    assert(intel_me_config(&m,0x70,4,true,true,&value));
    value=0xfff00c00;
    assert(intel_me_config(&m,0x78,4,true,true,&value));
    assert(!memcmp(&m,&before,sizeof m));
    unsigned bad[][2]={{0x6c,4},{0x80,4},{0x71,2},{0x76,4},{0x70,8},{0x70,0}};
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++)for(unsigned w=0;w<2;w++){
        value=123;assert(!intel_me_config(&m,bad[i][0],bad[i][1],w,false,&value));
        assert(value==123 && !memcmp(&m,&before,sizeof m));
    }
    assert(intel_me_stolen_size(&m,0x400000,&size) && size==0);
    intel_me_uncore_reset(&m);
    put(&m,0x74,4,0);put(&m,0x72,2,0x1234);
    assert(get(&m,0x70)==0x12300000 && get(&m,0x74)==0);
    put(&m,0x73,1,0x56);assert(get(&m,0x70)==0x56300000);
    put(&m,0x79,1,8);assert(get(&m,0x78)==0x800);
    put(&m,0x78,2,0xc00);before=m;
    put(&m,0x73,1,0);assert(!memcmp(&m,&before,sizeof m));
    puts("Intel ME base/mask enable, matching, paired locks, reset and rejection passed");
}
