#include "intel_dram_view.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define MB UINT64_C(0x100000)
#define GB4 UINT64_C(0x100000000)
struct policy {unsigned calls;bool reject,readonly;uint64_t last_logical,last_physical;};
static bool allow(void *context,uint64_t logical,uint64_t physical,size_t n,bool write){
    struct policy *p=context;p->calls++;p->last_logical=logical;p->last_physical=physical;
    return !p->reject && !(p->readonly && write) && !(physical<0x100000 && physical+n>0xa0000);
}
static void config(struct intel_dram_boundaries *b,unsigned offset,uint64_t value,bool wide){
    uint32_t v=(uint32_t)value;assert(intel_dram_config(b,offset,4,true,false,&v));
    if(wide){v=(uint32_t)(value>>32);assert(intel_dram_config(b,offset+4,4,true,false,&v));}
}
int main(void){
    struct intel_dram_boundaries b;intel_dram_uncore_reset(&b);
    struct guest_memory backing={.data=calloc(1,4*MB),.size=4*MB};assert(backing.data);
    struct policy p={0};
    struct intel_dram_view v={.boundaries=&b,.backing=&backing,.me_stolen_size=0,.allow=allow,.context=&p};
    /* Small synthetic topology, not a claimed Link hardware snapshot. */
    config(&b,0xa0,4*MB,true);config(&b,0xbc,2*MB,false);
    config(&b,0x90,GB4,true);config(&b,0x98,GB4+MB,true);config(&b,0xa8,GB4+2*MB,true);
    uint8_t *q=intel_dram_ptr(&v,GB4+123,4,true);assert(q==backing.data+2*MB+123);
    memcpy(q,"test",4);
    assert(!memcmp(backing.data+2*MB+123,"test",4));
    assert(intel_dram_ptr(&v,GB4+123,4,false)==q);
    assert(p.last_logical==GB4+123 && p.last_physical==2*MB+123);
    assert(intel_dram_ptr(&v,GB4+2*MB-1,1,false)==backing.data+4*MB-1);
    unsigned calls=p.calls;
    const uint64_t denied[]={2*MB,GB4-1,GB4+2*MB,UINT64_MAX};
    for(unsigned i=0;i<sizeof denied/sizeof denied[0];i++)assert(!intel_dram_ptr(&v,denied[i],2,true));
    assert(!intel_dram_ptr(&v,GB4+2*MB-1,2,true));
    assert(!intel_dram_ptr(&v,2*MB-1,2,true));
    assert(!intel_dram_ptr(&v,0,0,true) && !intel_dram_ptr(&v,0,SIZE_MAX,true));
    assert(p.calls==calls); /* Rejection before any platform callback. */
    assert(!intel_dram_ptr(&v,0x9ffff,2,false));
    p.reject=true;assert(!intel_dram_ptr(&v,GB4,1,true));p.reject=false;
    p.readonly=true;assert(!intel_dram_ptr(&v,GB4,1,true));
    assert(intel_dram_ptr(&v,GB4,1,false));p.readonly=false;
    v.allow=NULL;assert(!intel_dram_ptr(&v,GB4,1,false));v.allow=allow;
    /* New configuration must immediately change the actual backing offset. */
    config(&b,0xbc,3*MB,false);assert(!intel_dram_ptr(&v,GB4,1,true)); /* Incoherent window size. */
    config(&b,0x98,GB4,true);config(&b,0xa8,GB4+MB,true);
    assert(intel_dram_ptr(&v,GB4+123,1,true)==backing.data+3*MB+123);
    assert(backing.data[2*MB+123]=='t');
    /* ME storage at the top of physical memory is never returned. */
    v.me_stolen_size=MB;config(&b,0xbc,2*MB,false);
    assert(intel_dram_ptr(&v,GB4,1,false)==backing.data+2*MB);
    assert(!intel_dram_ptr(&v,GB4+MB,1,false));
    v.me_stolen_size=1;assert(!intel_dram_ptr(&v,GB4,1,false));
    v.me_stolen_size=5*MB;assert(!intel_dram_ptr(&v,0,1,false));
    v.me_stolen_size=0;
    /* Disabled reclaim must remove the high alias without touching bytes. */
    config(&b,0x90,GB4+2*MB,true);config(&b,0xa8,0,true);
    assert(!intel_dram_ptr(&v,GB4,1,false));
    assert(intel_dram_ptr(&v,MB,1,false)==backing.data+MB);
    assert(backing.data[2*MB+123]=='t');
    config(&b,0xa8,GB4,true);
    assert(intel_dram_ptr(&v,MB,1,false)==backing.data+MB);
    assert(!intel_dram_ptr(&v,GB4,1,false));
    config(&b,0xa0,5*MB,true);assert(!intel_dram_ptr(&v,MB,1,false));
    intel_dram_uncore_reset(&b);assert(!intel_dram_ptr(&v,0,1,false));
    free(backing.data);
    /* Intel's 5 GiB example: reserve address space, commit only touched pages.
     * Test-only sparse allocation avoids consuming 5 GiB of host RAM. The
     * production backing contract still requires accessible returned ranges. */
    backing.size=(size_t)(GB4+1024*MB);
    backing.data=VirtualAlloc(NULL,backing.size,MEM_RESERVE,PAGE_READWRITE);assert(backing.data);
    assert(VirtualAlloc(backing.data+3*1024*MB,4096,MEM_COMMIT,PAGE_READWRITE));
    assert(VirtualAlloc(backing.data+GB4,4096,MEM_COMMIT,PAGE_READWRITE));
    config(&b,0xa0,GB4+1024*MB,true);config(&b,0xbc,3*1024*MB,false);
    config(&b,0x90,GB4+1024*MB,true);config(&b,0x98,GB4+2047*MB,true);
    config(&b,0xa8,GB4+2048*MB,true);
    q=intel_dram_ptr(&v,GB4+17,1,true);assert(q==backing.data+GB4+17);*q=0x51;
    q=intel_dram_ptr(&v,GB4+1024*MB+17,1,true);assert(q==backing.data+3*1024*MB+17);*q=0x72;
    assert(backing.data[GB4+17]==0x51 && backing.data[3*1024*MB+17]==0x72);
    assert(!intel_dram_ptr(&v,GB4+1024*MB-1,2,true));
    assert(!intel_dram_ptr(&v,3*1024*MB,1,true));
    config(&b,0x90,GB4,true); /* Overlaps usable high memory. */
    assert(!intel_dram_ptr(&v,GB4,1,false));
    config(&b,0x90,GB4+1024*MB,true);
    config(&b,0xa8,GB4+2049*MB,true);assert(!intel_dram_ptr(&v,GB4,1,false));
    config(&b,0xa8,GB4+2048*MB,true);
    v.me_stolen_size=MB;
    assert(intel_dram_ptr(&v,GB4+1023*MB-1,1,false)==backing.data+GB4+1023*MB-1);
    assert(!intel_dram_ptr(&v,GB4+1023*MB,1,false));
    assert(intel_dram_ptr(&v,GB4+1024*MB+17,1,false)==backing.data+3*1024*MB+17);
    v.me_stolen_size=0;
    /* A logical gap before reclaim must not resolve to unbacked DRAM. */
    config(&b,0x90,GB4+2048*MB,true);config(&b,0x98,GB4+3071*MB,true);
    config(&b,0xa8,GB4+3072*MB,true);
    assert(!intel_dram_ptr(&v,GB4+1024*MB,1,false));
    assert(intel_dram_ptr(&v,GB4+2048*MB+17,1,false)==backing.data+3*1024*MB+17);
    /* Disable reclaim while retaining directly mapped high memory. */
    config(&b,0x90,GB4+4096*MB,true);config(&b,0xa8,GB4+1024*MB,true);
    assert(intel_dram_ptr(&v,GB4+17,1,false)==backing.data+GB4+17);
    assert(!intel_dram_ptr(&v,GB4+1024*MB,1,false));
    v.me_stolen_size=MB;config(&b,0xa8,GB4+1023*MB,true);
    assert(intel_dram_ptr(&v,GB4+17,1,false)==backing.data+GB4+17);
    assert(!intel_dram_ptr(&v,GB4+1023*MB,1,false));
    assert(VirtualFree(backing.data,0,MEM_RELEASE));
    puts("Intel DRAM reclaim reaches backing bytes; holes, reservations and incoherent maps reject");
}
