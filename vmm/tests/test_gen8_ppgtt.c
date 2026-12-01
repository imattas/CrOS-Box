#include "gen8_ppgtt.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void wr64(struct guest_memory *m,uint64_t a,uint64_t v) {
    assert(a+8<=m->size);memcpy(m->data+a,&v,8);
}

int main(void) {
    uint8_t bytes[0x10000];memset(bytes,0,sizeof bytes);
    struct guest_memory m={bytes,sizeof bytes};
    const uint64_t root=0x1000, pdpt=0x2000, pd=0x3000, pt=0x4000;
    const uint64_t va=UINT64_C(0x12345000), phys=UINT64_C(0x56789000);
    wr64(&m,root+((va>>39)&0x1ff)*8,pdpt|1);
    wr64(&m,pdpt+((va>>30)&0x1ff)*8,pd|1);
    wr64(&m,pd+((va>>21)&0x1ff)*8,pt|1);
    wr64(&m,pt+((va>>12)&0x1ff)*8,phys|1);
    uint64_t out=0;assert(gen8_ppgtt_translate(&m,root,va,&out)&&out==phys);
    out=UINT64_C(0xdeadbeef);assert(!gen8_ppgtt_translate(&m,root,va+0x1000,&out)&&out==UINT64_C(0xdeadbeef));
    wr64(&m,pd+((va>>21)&0x1ff)*8,pt|0x81);
    out=UINT64_C(0xdeadbeef);assert(!gen8_ppgtt_translate(&m,root,va,&out)&&out==UINT64_C(0xdeadbeef));
    wr64(&m,pd+((va>>21)&0x1ff)*8,pt|1);
    out=UINT64_C(0xdeadbeef);assert(!gen8_ppgtt_translate(&m,root+1,va,&out)&&out==UINT64_C(0xdeadbeef));
    out=UINT64_C(0xdeadbeef);assert(!gen8_ppgtt_translate(&m,root,UINT64_C(1)<<48,&out)&&out==UINT64_C(0xdeadbeef));
    wr64(&m,root+((va>>39)&0x1ff)*8,UINT64_C(0x8000000000)|1);
    out=UINT64_C(0xdeadbeef);assert(!gen8_ppgtt_translate(&m,root,va,&out)&&out==UINT64_C(0xdeadbeef));
    puts("Gen8/9 4-level PPGTT translation, bounds and explicit-stop tests passed");
    return 0;
}
