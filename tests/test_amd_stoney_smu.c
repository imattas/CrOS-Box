#include "amd_stoney_smu.h"
#include <assert.h>
#include <stdio.h>

struct backend { unsigned calls; };
static bool notify(void *ctx,uint32_t message,uint32_t argument,uint32_t *response)
{ struct backend *b=ctx; b->calls++; if(message!=0x12 || argument!=0x55)return false;*response=1;return true; }

int main(void)
{
    struct backend b={0}; struct amd_stoney_smu s; uint32_t v=99;
    assert(amd_stoney_smu_init(&s,&b,notify));
    assert(!amd_stoney_smu_read(&s,AMD_STONEY_SMC_RESPONSE,4,&v) && v==99);
    assert(amd_stoney_smu_write(&s,AMD_STONEY_SMC_MSG_ARG0,4,0x55));
    assert(!amd_stoney_smu_write(&s,AMD_STONEY_SMC_MESSAGE,4,0x13) && b.calls==1);
    assert(!amd_stoney_smu_read(&s,AMD_STONEY_SMC_RESPONSE,4,&v));
    assert(amd_stoney_smu_write(&s,AMD_STONEY_SMC_MESSAGE,4,0x12));
    assert(amd_stoney_smu_read(&s,AMD_STONEY_SMC_RESPONSE,4,&v) && v==1);
    assert(b.calls==2);
    assert(amd_stoney_smu_write(&s,AMD_STONEY_SMC_IND_INDEX,4,0x40));
    assert(amd_stoney_smu_write(&s,AMD_STONEY_SMC_IND_ACCESS,4,0xffffffff));
    assert(amd_stoney_smu_read(&s,AMD_STONEY_SMC_IND_ACCESS,4,&v) && v==0xff);
    assert(!amd_stoney_smu_write(&s,AMD_STONEY_SMC_IND_INDEX,4,3));
    assert(!amd_stoney_smu_write(&s,AMD_STONEY_SMC_RESPONSE,4,0));
    assert(!amd_stoney_smu_read(&s,AMD_STONEY_SMC_IND_DATA,4,&v));
    assert(!amd_stoney_smu_write(&s,AMD_STONEY_SMC_MESSAGE,2,0x12));
    puts("Stoney SMU message/response and indexed-register contract passed");
    return 0;
}
