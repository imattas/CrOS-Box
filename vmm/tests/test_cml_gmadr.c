#include "cml_gmadr.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static bool allow(void *c,uint64_t a,size_t n,bool w) {
    (void)n;(void)w;return !c || a<*(uint64_t *)c;
}
int main(void) {
    struct gen9_gtt_window *g=gen9_gtt_window_create(8388608);assert(g);
    struct cml_gmadr b;uint32_t v;
    struct gen9_fences fences;gen9_fences_reset(&fences,true);
    const unsigned enc[]={0,1,3,7,15,31};
    for(unsigned i=0;i<6;i++) {
        assert(cml_gmadr_init(&b,g,(uint8_t)(enc[i]|0xa0)));
        assert(b.bar.size==(UINT64_C(128)<<20<<i));
        assert(cml_gmadr_config(&b,0x62,1,false,&v) && v==(enc[i]|0xa0));
        assert(cml_gmadr_config(&b,0x18,4,false,&v) && v==12);
        v=UINT32_MAX;assert(cml_gmadr_config(&b,0x18,4,true,&v));
        assert(cml_gmadr_config(&b,0x18,4,false,&v));
        assert(v==((uint32_t)~(b.bar.size-1)|12));
    }
    for(unsigned i=0;i<32;i++)if(i!=0 && i!=1 && i!=3 && i!=7 && i!=15 && i!=31) {
        struct cml_gmadr saved=b;
        assert(!cml_gmadr_init(&b,g,(uint8_t)i));assert(!memcmp(&b,&saved,sizeof b));
    }
    assert(cml_gmadr_init(&b,g,1));v=0xd0000000;
    assert(cml_gmadr_config(&b,0x18,4,true,&v));
    uint64_t pte=0x2001;assert(gen9_gtt_window_access(g,0x800000,8,true,&pte));
    pte=0x5001;assert(gen9_gtt_window_access(g,0x800008,8,true,&pte));
    uint8_t ram[32768]={0},data[4]={1,2,3,4},out[4]={0};
    struct guest_memory m={ram,sizeof ram};
#define X(en,ready,linear,a,p,n,w,ctx) cml_gmadr_transfer(&b,en,ready,(linear)?&fences:NULL,&m,a,p,n,w,allow,ctx)
    assert(X(true,true,true,0xd0000ffe,data,4,true,NULL));
    assert(ram[0x2ffe]==1 && ram[0x2fff]==2 && ram[0x5000]==3 && ram[0x5001]==4);
    assert(X(true,true,true,0xd0000ffe,out,4,false,NULL) && !memcmp(out,data,4));
    v=0x1003;assert(gen9_fences_access(&fences,true,0x100004,4,true,&v));
    v=0x1001;assert(gen9_fences_access(&fences,true,0x100000,4,true,&v));
    assert(X(true,true,true,0xd0000ffe,data,4,true,NULL));
    assert(X(true,true,true,0xd0000000,data,4,true,NULL));
    gen9_fences_reset(&fences,false);
    assert(X(true,true,true,0xd0000ffe,data,4,true,NULL));
    v=0;assert(gen9_fences_access(&fences,true,0x100000,4,true,&v));
    assert(X(true,true,true,0xd0000ffe,out,4,false,NULL));
    uint8_t saved_ram[sizeof ram];memcpy(saved_ram,ram,sizeof ram);
    uint64_t deny=0x5000;data[0]=99;
    assert(!X(true,true,true,0xd0000ffe,data,4,true,&deny));
    assert(!memcmp(ram,saved_ram,sizeof ram));
    memset(out,77,4);assert(!X(true,true,true,0xd0000ffe,out,4,false,&deny));
    for(unsigned i=0;i<4;i++)assert(out[i]==77);
    assert(!X(false,true,true,0xd0000000,data,4,true,NULL));
    assert(!X(true,false,true,0xd0000000,data,4,true,NULL));
    assert(!X(true,true,false,0xd0000000,data,4,true,NULL));
    assert(!X(true,true,true,0xcfffffff,data,4,true,NULL));
    assert(!X(true,true,true,0xdfffffff,data,4,true,NULL));
    assert(!X(true,true,true,0xd0002000,out,4,false,NULL)); /* unknown PTE */
    pte=0;assert(gen9_gtt_window_access(g,0x800008,8,true,&pte));
    assert(!X(true,true,true,0xd0000ffe,data,4,true,NULL));
    pte=0x8001;assert(gen9_gtt_window_access(g,0x800008,8,true,&pte));
    assert(!X(true,true,true,0xd0000ffe,data,4,true,NULL)); /* outside RAM */
    assert(!memcmp(ram,saved_ram,sizeof ram));
    assert(!X(true,true,true,0xd0000000,ram,4,false,NULL));
    assert(!X(true,true,true,0xd0000000,&b,4,false,NULL));
    v=1;assert(cml_gmadr_config(&b,0x1c,4,true,&v));
    assert(!X(true,true,true,0xd0000000,out,4,false,NULL));
    assert(X(true,true,true,0x1d0000000ULL,out,4,false,NULL));
    v=0x80;assert(cml_gmadr_config(&b,0x1c,4,true,&v));
    assert(!X(true,true,true,0x80d0000000ULL,out,4,false,NULL));
    assert(cml_gmadr_config(&b,0x1c,4,false,&v) && v==0x80);
    v=0;assert(!cml_gmadr_config(&b,0x62,1,true,&v));
    assert(!cml_gmadr_config(&b,0x62,2,false,&v));
    assert(!cml_gmadr_config(&b,0x19,2,true,&v));
    assert(!cml_gmadr_config(&b,0x20,4,false,&v));
    assert(!cml_gmadr_init(NULL,g,1));assert(!cml_gmadr_init(&b,NULL,1));
    assert(cml_gmadr_init(&b,g,1));
    assert(X(true,true,true,0,out,4,false,NULL)); /* init does not clear GGTT/RAM */
    /* Exercise the last mapped page of each canonical aperture, including 4 GiB. */
    for(unsigned i=0;i<6;i++) {
        assert(cml_gmadr_init(&b,g,(uint8_t)enc[i]));
        v=2;assert(cml_gmadr_config(&b,0x1c,4,true,&v));
        uint64_t end=UINT64_C(0x200000000)+b.bar.size;
        pte=0x6001;
        assert(gen9_gtt_window_access(g,0x800000+(b.bar.size/4096-1)*8,8,true,&pte));
        assert(X(true,true,true,end-4,data,4,true,NULL));
        assert(!memcmp(ram+0x6ffc,data,4));
        memset(out,77,4);
        assert(!X(true,true,true,end-3,out,4,false,NULL));
        for(unsigned j=0;j<4;j++)assert(out[j]==77);
        assert(!X(true,true,true,end,out,1,false,NULL));
    }
    assert(!X(true,true,true,UINT64_MAX,out,4,false,NULL));
    assert(!X(true,true,true,0x200000000ULL,out,0,false,NULL));
    assert(!X(true,true,true,0x200000000ULL,out,4097,false,NULL));
    assert(!cml_gmadr_transfer(&b,true,true,&fences,&m,0x200000000ULL,out,4,false,NULL,NULL));
    v=UINT32_MAX;assert(cml_gmadr_config(&b,0x1c,4,true,&v));
    assert(cml_gmadr_config(&b,0x1c,4,false,&v) && v==UINT32_MAX);
    assert(!X(true,true,true,0xffffffff00000000ULL,out,4,false,NULL));
    assert(cml_gmadr_init(&b,g,1));gen9_fences_reset(&fences,true);
    pte=0x5001;assert(gen9_gtt_window_access(g,0x800008,8,true,&pte));
    v=0x1001;assert(gen9_fences_access(&fences,true,0x100004,4,true,&v));
    v=3;assert(gen9_fences_access(&fences,true,0x100000,4,true,&v));
    assert(X(true,true,true,127,data,4,true,NULL));
    assert(ram[0x2e0f]==data[0] && !memcmp(ram+0x5000,data+1,3));
    assert(X(true,true,true,127,out,4,false,NULL) && !memcmp(out,data,4));
    memcpy(saved_ram,ram,sizeof ram);data[0]++;
    assert(!X(true,true,true,127,data,4,true,&deny));
    assert(!memcmp(saved_ram,ram,sizeof ram));
    memset(out,77,4);assert(!X(true,true,true,127,out,4,false,&deny));
    for(unsigned j=0;j<4;j++)assert(out[j]==77);
    pte=0;assert(gen9_gtt_window_access(g,0x800008,8,true,&pte));
    assert(!X(true,true,true,127,data,4,true,NULL));
    assert(!memcmp(saved_ram,ram,sizeof ram));
    assert(!X(true,true,true,127,&fences,4,false,NULL));
    b.bar.size=0;v=77;assert(!cml_gmadr_config(&b,0x18,4,false,&v) && v==77);
    gen9_gtt_window_destroy(g);
    puts("Comet Lake GMADR sizing, linear GGTT memory effects and rejection passed");
}
