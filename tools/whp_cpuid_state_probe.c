/* Native WHP state observation; no Intel identity or CPUID overrides.
 * Compare guest leaf 1 and the query API after actual guest CR4 writes. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../include/cpuid_osxsave.h"
#define CHECK(call) do {HRESULT h=(call);if(FAILED(h)){fprintf(stderr,"%s: %08lx\n",#call,(unsigned long)h);goto done;}}while(0)
int main(void){
    int status=1;BOOL created=FALSE;WHV_PARTITION_HANDLE p=NULL;
    uint8_t *ram=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram)return 1;
    CHECK(WHvCreatePartition(&p));UINT32 count=1;
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    /* Match the existing restricted-XSAVE probe: CET features need state
     * components absent from the requested x87/SSE/AVX configuration. */
    WHV_PROCESSOR_FEATURES_BANKS banks={0};UINT32 written=0;
    banks.BanksCount=WHV_PROCESSOR_FEATURES_BANKS_COUNT;
    CHECK(WHvGetCapability(WHvCapabilityCodeProcessorFeaturesBanks,&banks,sizeof banks,&written));
    if(written!=sizeof banks || banks.BanksCount!=WHV_PROCESSOR_FEATURES_BANKS_COUNT)goto done;
    banks.Bank1.CetSsSupport=0;banks.Bank1.CetIbtSupport=0;
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorFeaturesBanks,&banks,sizeof banks));
    WHV_PROCESSOR_XSAVE_FEATURES features={0};features.XsaveSupport=1;features.AvxSupport=1;
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorXsaveFeatures,&features,sizeof features));
    WHV_EXTENDED_VM_EXITS exits={0};exits.ExceptionExit=1;UINT64 exceptions=(1ULL<<6)|(1ULL<<13);
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExceptionExitBitmap,&exceptions,sizeof exceptions));
    CHECK(WHvSetupPartition(p));CHECK(WHvCreateVirtualProcessor(p,0,0));created=TRUE;
    CHECK(WHvMapGpaRange(p,ram,0,4096,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    WHV_REGISTER_NAME setup_names[]={WHvX64RegisterCr0,WHvX64RegisterCr4,WHvX64RegisterCs,WHvX64RegisterRflags};
    WHV_REGISTER_VALUE setup[4]={0};setup[0].Reg64=0x13;setup[1].Reg64=0x600;
    setup[2].Segment.Selector=8;setup[2].Segment.Limit=0xffffffff;setup[2].Segment.Attributes=0xc09b;
    setup[3].Reg64=2;CHECK(WHvSetVirtualProcessorRegisters(p,0,setup_names,4,setup));
    uint32_t baseline[4]={0};
    puts("{\"scope\":\"native WHP guest CR4/CPUID versus API; no Intel profile\",\"samples\":[");
    for(unsigned round=0;round<3;round++){
        uint32_t cr4=round==1?0x40600:0x600;
        /* mov eax,cr4-value; mov cr4,eax; mov eax,1; mov ecx,1bh; cpuid; hlt */
        uint8_t code[]={0xb8,0,0,0,0,0x0f,0x22,0xe0,0xb8,1,0,0,0,0xb9,0x1b,0,0,0,0x0f,0xa2,0xf4};
        memcpy(code+1,&cr4,4);memcpy(ram,code,sizeof code);
        WHV_REGISTER_NAME rip=WHvX64RegisterRip;WHV_REGISTER_VALUE zero={0};
        CHECK(WHvSetVirtualProcessorRegisters(p,0,&rip,1,&zero));
        WHV_RUN_VP_EXIT_CONTEXT out;CHECK(WHvRunVirtualProcessor(p,0,&out,sizeof out));
        if(out.ExitReason!=WHvRunVpExitReasonX64Halt || out.VpContext.Rip!=sizeof code){
            fprintf(stderr,"Unexpected exit=%u rip=%llu\n",out.ExitReason,(unsigned long long)out.VpContext.Rip);goto done;
        }
        WHV_REGISTER_NAME names[]={WHvX64RegisterRax,WHvX64RegisterRbx,WHvX64RegisterRcx,WHvX64RegisterRdx,WHvX64RegisterCr4};
        WHV_REGISTER_VALUE values[5];CHECK(WHvGetVirtualProcessorRegisters(p,0,names,5,values));
        uint32_t guest[4];for(unsigned i=0;i<4;i++)guest[i]=(uint32_t)values[i].Reg64;
        if(values[4].Reg64!=cr4 || !(guest[2]&(1u<<26)) ||
           !!(guest[2]&(1u<<27))!=!!(cr4&(1u<<18))){fputs("Guest CR4/OSXSAVE contract failed\n",stderr);goto done;}
        if(!round)memcpy(baseline,guest,sizeof baseline);
        else if(guest[0]!=baseline[0] || guest[1]!=baseline[1] || guest[3]!=baseline[3] ||
                (guest[2]&~(1u<<27))!=(baseline[2]&~(1u<<27))){fputs("Unexpected other CPUID changes\n",stderr);goto done;}
        uint32_t modeled_ecx;
        if(!cpuid_osxsave_ecx(baseline[2],values[4].Reg64,&modeled_ecx) || modeled_ecx!=guest[2]){
            fputs("OSXSAVE policy differs from actual guest CPUID\n",stderr);goto done;
        }
        WHV_CPUID_OUTPUT api;CHECK(WHvGetVirtualProcessorCpuidOutput(p,0,1,0x1b,&api));
        printf("%s{\"cr4\":\"%08x\",\"guest\":[\"%08x\",\"%08x\",\"%08x\",\"%08x\"],"
               "\"api\":[\"%08x\",\"%08x\",\"%08x\",\"%08x\"],\"modeled_ecx\":\"%08x\",\"equal\":%s}",
               round?",\n":"",cr4,guest[0],guest[1],guest[2],guest[3],api.Eax,api.Ebx,api.Ecx,api.Edx,modeled_ecx,
               guest[0]==api.Eax&&guest[1]==api.Ebx&&guest[2]==api.Ecx&&guest[3]==api.Edx?"true":"false");
    }
    puts("\n]}");status=0;
done:
    if(created && FAILED(WHvDeleteVirtualProcessor(p,0)))status=1;
    if(p && FAILED(WHvDeletePartition(p)))status=1;
    VirtualFree(ram,0,MEM_RELEASE);return status;
}
