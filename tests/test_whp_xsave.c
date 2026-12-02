/* Synthetic instructions, no CPUID overrides or original guest changes.
 * Establish backend state restrictions independently of Link CPU identity. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define CHECK(c) do {HRESULT hr=(c);if(FAILED(hr)){fprintf(stderr,"%s: %08lx\n",#c,(unsigned long)hr);return 1;}}while(0)

static int run(WHV_PARTITION_HANDLE p,uint8_t *ram,const uint8_t *code,size_t size,
               UINT64 eax,bool fault) {
    memcpy(ram,code,size);
    WHV_REGISTER_NAME names[]={WHvX64RegisterRip,WHvX64RegisterRax,WHvX64RegisterRcx,WHvX64RegisterRdx};
    WHV_REGISTER_VALUE values[4]={0};values[1].Reg64=eax;
    CHECK(WHvSetVirtualProcessorRegisters(p,0,names,4,values));
    WHV_RUN_VP_EXIT_CONTEXT out;
    CHECK(WHvRunVirtualProcessor(p,0,&out,sizeof out));
    if(fault) {
        assert(out.ExitReason==WHvRunVpExitReasonException);
        assert(out.VpContext.Rip==0 && out.VpException.ExceptionType==13);
        assert(out.VpException.ExceptionInfo.ErrorCodeValid && out.VpException.ErrorCode==0);
        assert(!out.VpException.ExceptionInfo.SoftwareException);
    } else {
        assert(out.ExitReason==WHvRunVpExitReasonX64Halt && out.VpContext.Rip==size);
    }
    return 0;
}
int main(void) {
    uint8_t *ram=VirtualAlloc(NULL,0x4000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);assert(ram);
    WHV_PARTITION_HANDLE p;CHECK(WHvCreatePartition(&p));UINT32 count=1,written=0;
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    WHV_PROCESSOR_FEATURES_BANKS banks={0};banks.BanksCount=WHV_PROCESSOR_FEATURES_BANKS_COUNT;
    CHECK(WHvGetCapability(WHvCapabilityCodeProcessorFeaturesBanks,&banks,sizeof banks,&written));
    assert(written==sizeof banks && banks.BanksCount==WHV_PROCESSOR_FEATURES_BANKS_COUNT);
    banks.Bank1.CetSsSupport=0;banks.Bank1.CetIbtSupport=0;
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorFeaturesBanks,&banks,sizeof banks));
    WHV_PROCESSOR_XSAVE_FEATURES features={0};
    features.XsaveSupport=1;features.XsaveoptSupport=1;features.AvxSupport=1;
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorXsaveFeatures,&features,sizeof features));
    WHV_EXTENDED_VM_EXITS exits={0};exits.ExceptionExit=1;
    UINT64 exceptions=(1ULL<<6)|(1ULL<<13);
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExceptionExitBitmap,&exceptions,sizeof exceptions));
    CHECK(WHvSetupPartition(p));CHECK(WHvCreateVirtualProcessor(p,0,0));
    CHECK(WHvMapGpaRange(p,ram,0,0x4000,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    WHV_REGISTER_NAME names[]={WHvX64RegisterCr0,WHvX64RegisterCr4,WHvX64RegisterCs,WHvX64RegisterDs,WHvX64RegisterRflags};
    WHV_REGISTER_VALUE values[5]={0};values[0].Reg64=0x13;values[1].Reg64=0x40600;
    values[2].Segment.Selector=8;values[2].Segment.Limit=0xffffffff;values[2].Segment.Attributes=0xc09b;
    values[3].Segment.Selector=16;values[3].Segment.Limit=0xffffffff;values[3].Segment.Attributes=0xc093;
    values[4].Reg64=2;CHECK(WHvSetVirtualProcessorRegisters(p,0,names,5,values));
    WHV_CPUID_OUTPUT cpuid;
    CHECK(WHvGetVirtualProcessorCpuidOutput(p,0,0xd,0,&cpuid));
    assert(cpuid.Eax==7 && cpuid.Ecx==0x340 && cpuid.Edx==0);
    CHECK(WHvGetVirtualProcessorCpuidOutput(p,0,0xd,1,&cpuid));
    assert(cpuid.Eax==1 && cpuid.Ecx==0 && cpuid.Edx==0);
    for(UINT32 sub=5;sub<=7;sub++) {
        CHECK(WHvGetVirtualProcessorCpuidOutput(p,0,0xd,sub,&cpuid));
        assert(!(cpuid.Eax|cpuid.Ebx|cpuid.Ecx|cpuid.Edx));
    }
    const uint8_t xset[]={0x0f,0x01,0xd1,0xf4},xget[]={0x0f,0x01,0xd0,0xf4};
    assert(run(p,ram,xset,sizeof xset,7,false)==0);
    assert(run(p,ram,xget,sizeof xget,0,false)==0);
    WHV_REGISTER_NAME read_names[]={WHvX64RegisterRax,WHvX64RegisterRdx,WHvX64RegisterXCr0};
    WHV_REGISTER_VALUE read[3];CHECK(WHvGetVirtualProcessorRegisters(p,0,read_names,3,read));
    assert(read[0].Reg64==7 && read[1].Reg64==0 && read[2].Reg64==7);
    CHECK(WHvGetVirtualProcessorCpuidOutput(p,0,0xd,0,&cpuid));assert(cpuid.Ebx==0x340);
    const uint8_t save[]={0xc5,0xfe,0x6f,0x05,0x00,0x20,0,0, /* vmovdqu ymm0,[2000h] */
        0x0f,0xae,0x25,0x00,0x10,0,0,0xf4}; /* xsave [1000h]; hlt */
    for(unsigned i=0;i<32;i++)ram[0x2000+i]=(uint8_t)(i+1);
    memset(ram+0x1340,0xa5,64);
    assert(run(p,ram,save,sizeof save,7,false)==0);
    assert(!memcmp(ram+0x10a0,ram+0x2000,16));
    assert(!memcmp(ram+0x1240,ram+0x2010,16));
    UINT64 bitmap;memcpy(&bitmap,ram+0x1200,8);assert((bitmap&6)==6 && !(bitmap&~7ULL));
    for(unsigned i=0;i<64;i++)assert(ram[0x1340+i]==0xa5);
    const uint8_t restore[]={0xc5,0xfc,0x77, /* vzeroall */
        0x0f,0xae,0x2d,0x00,0x10,0,0, /* xrstor [1000h] */
        0xc5,0xfe,0x7f,0x05,0x00,0x30,0,0,0xf4}; /* vmovdqu [3000h],ymm0 */
    assert(run(p,ram,restore,sizeof restore,7,false)==0);
    assert(!memcmp(ram+0x3000,ram+0x2000,32));
    assert(run(p,ram,xset,sizeof xset,0xe7,true)==0);
    CHECK(WHvGetVirtualProcessorRegisters(p,0,read_names,3,read));assert(read[2].Reg64==7);
    CHECK(WHvDeleteVirtualProcessor(p,0));CHECK(WHvDeletePartition(p));VirtualFree(ram,0,MEM_RELEASE);
    puts("WHP restricted XSAVE: guest XSETBV/XGETBV, YMM save/restore and AVX-512 state rejection passed");
    return 0;
}
