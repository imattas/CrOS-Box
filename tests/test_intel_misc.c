#include "intel_misc.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    struct intel_misc state={0};uint64_t value=0x1234;uint32_t eax=13;
    assert(intel_misc_read(&state,&value)==INTEL_MISC_INVALID && value==0x1234);
    assert(intel_misc_write(&state,0)==INTEL_MISC_INVALID);
    assert(intel_misc_leaf0(&state,&eax)==INTEL_MISC_INVALID && eax==13);
    /* Synthetic test snapshot, deliberately not represented as Link hardware:
     * fast strings on, BTS/PEBS unavailable, legacy CPUID limit on. */
    const uint64_t base=UINT64_C(1)|(UINT64_C(1)<<11)|(UINT64_C(1)<<12);
    assert(intel_misc_init(&state,base|INTEL_MISC_CPUID_LIMIT,13)==INTEL_MISC_OK);
    assert(intel_misc_leaf0(&state,&eax)==INTEL_MISC_OK && eax==2);
    /* The pinned original early_init_intel read/modify/write sequence. */
    assert(intel_misc_read(&state,&value)==INTEL_MISC_OK);
    assert(value & INTEL_MISC_CPUID_LIMIT);
    assert(intel_misc_write(&state,value&~INTEL_MISC_CPUID_LIMIT)==INTEL_MISC_OK);
    eax=13;assert(intel_misc_leaf0(&state,&eax)==INTEL_MISC_OK && eax==13);
    assert(intel_misc_read(&state,&value)==INTEL_MISC_OK && value==base);
    assert(intel_misc_write(&state,value|INTEL_MISC_CPUID_LIMIT)==INTEL_MISC_OK);
    eax=13;assert(intel_misc_leaf0(&state,&eax)==INTEL_MISC_OK && eax==2);
    const struct intel_misc saved=state;
    for(unsigned bit=0;bit<64;bit++) {
        if(bit==22)continue;
        assert(intel_misc_write(&state,state.value^(UINT64_C(1)<<bit))==INTEL_MISC_UNSUPPORTED);
        assert(memcmp(&state,&saved,sizeof state)==0);
    }
    assert(intel_misc_write(&state,state.value)==INTEL_MISC_OK);
    assert(intel_misc_leaf0(&state,&state.basic_max)==INTEL_MISC_INVALID);
    assert(memcmp(&state,&saved,sizeof state)==0);
    eax=12;assert(intel_misc_leaf0(&state,&eax)==INTEL_MISC_INVALID && eax==12);
    assert(intel_misc_init(&state,base|(UINT64_C(1)<<3),13)==INTEL_MISC_INVALID);
    assert(intel_misc_init(&state,base|(UINT64_C(1)<<17),13)==INTEL_MISC_INVALID);
    assert(intel_misc_init(&state,base,2)==INTEL_MISC_INVALID);
    assert(intel_misc_init(&state,base,256)==INTEL_MISC_INVALID);
    assert(memcmp(&state,&saved,sizeof state)==0);
    assert(intel_misc_init(&state,base,3)==INTEL_MISC_OK);
    eax=3;assert(intel_misc_leaf0(&state,&eax)==INTEL_MISC_OK && eax==3);
    assert(intel_misc_init(&state,base,255)==INTEL_MISC_OK);
    eax=255;assert(intel_misc_leaf0(&state,&eax)==INTEL_MISC_OK && eax==255);
    assert(intel_misc_init(NULL,base,13)==INTEL_MISC_INVALID);
    assert(intel_misc_read(NULL,&value)==INTEL_MISC_INVALID);
    assert(intel_misc_read(&state,NULL)==INTEL_MISC_INVALID);
    assert(intel_misc_write(NULL,0)==INTEL_MISC_INVALID);
    assert(intel_misc_leaf0(NULL,&eax)==INTEL_MISC_INVALID);
    assert(intel_misc_leaf0(&state,NULL)==INTEL_MISC_INVALID);
    /* Published Dell i5-3427U observation, NOT a Link reset value. No thermal
     * or other undocumented bit-3 transition is inferred from this sample. */
    const uint64_t observed=UINT64_C(0x850089);
    assert(intel_misc_init(&state,observed,13)==INTEL_MISC_INVALID);
    assert(intel_misc_init_preserved(&state,observed,13,INTEL_MISC_PRESERVE_BIT3)==INTEL_MISC_OK);
    assert(intel_misc_read(&state,&value)==INTEL_MISC_OK && value==observed);
    assert(intel_misc_write(&state,value|INTEL_MISC_CPUID_LIMIT)==INTEL_MISC_OK);
    eax=13;assert(intel_misc_leaf0(&state,&eax)==INTEL_MISC_OK && eax==2);
    assert(intel_misc_read(&state,&value)==INTEL_MISC_OK && value==(observed|INTEL_MISC_CPUID_LIMIT));
    assert(intel_misc_write(&state,value&~INTEL_MISC_CPUID_LIMIT)==INTEL_MISC_OK);
    assert(intel_misc_read(&state,&value)==INTEL_MISC_OK && value==observed);
    const struct intel_misc preserved=state;
    assert(intel_misc_read(&state,&state.preserved_mask)==INTEL_MISC_INVALID);
    assert(!memcmp(&state,&preserved,sizeof state));
    for(unsigned bit=0;bit<64;bit++) {
        if(bit!=22)assert(intel_misc_write(&state,observed^(UINT64_C(1)<<bit))==INTEL_MISC_UNSUPPORTED);
        if(bit!=3)assert(intel_misc_init_preserved(&state,observed,13,UINT64_C(1)<<bit)==INTEL_MISC_INVALID);
        assert(!memcmp(&state,&preserved,sizeof state));
    }
    assert(intel_misc_init_preserved(&state,observed|(UINT64_C(1)<<17),13,INTEL_MISC_PRESERVE_BIT3)==INTEL_MISC_INVALID);
    assert(intel_misc_init_preserved(&state,observed,2,INTEL_MISC_PRESERVE_BIT3)==INTEL_MISC_INVALID);
    assert(intel_misc_init_preserved(NULL,observed,13,INTEL_MISC_PRESERVE_BIT3)==INTEL_MISC_INVALID);
    assert(!memcmp(&state,&preserved,sizeof state));
    assert(intel_misc_init(&state,base,13)==INTEL_MISC_OK && state.preserved_mask==0);
    assert(intel_misc_write(&state,base|INTEL_MISC_PRESERVE_BIT3)==INTEL_MISC_UNSUPPORTED);
    /* Serialization coverage for every defined field, including high bits.
     * This is not a coherent hardware-profile configuration. */
    const uint64_t all_fields=(UINT64_C(1)<<0)|(UINT64_C(1)<<7)|(UINT64_C(1)<<11)|
        (UINT64_C(1)<<12)|(UINT64_C(1)<<16)|(UINT64_C(1)<<18)|(UINT64_C(1)<<22)|
        (UINT64_C(1)<<23)|(UINT64_C(1)<<34)|(UINT64_C(1)<<38);
    assert(intel_misc_init(&state,all_fields,13)==INTEL_MISC_OK);
    assert(intel_misc_read(&state,&value)==INTEL_MISC_OK && value==all_fields);
    assert(intel_misc_write(&state,all_fields&~INTEL_MISC_CPUID_LIMIT)==INTEL_MISC_OK);
    assert(intel_misc_read(&state,&value)==INTEL_MISC_OK && value==(all_fields&~INTEL_MISC_CPUID_LIMIT));
    puts("Intel CPUID-limit state, original-kernel sequence and unsupported-write preservation passed");
    return 0;
}
