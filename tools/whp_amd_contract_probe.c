/* Diagnostic partitions only. Observe actual CPUID/RDMSR with optional OSVW
 * and invariant-TSC masks; never fabricate an MSR result or resume an
 * unsupported instruction. No original ChromeOS guest runs in this probe. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "../include/amd_cpu_policy.h"
#define CHECK(x) do { HRESULT h=(x);if(FAILED(h)){fprintf(stderr,"%s: %08lx\n",#x,(unsigned long)h);goto done;} }while(0)
static int probe(unsigned masked,uint32_t baseline[4][4]) {
    int status=1;BOOL created=FALSE;WHV_PARTITION_HANDLE p=NULL;
    uint8_t *ram=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram)return 1;
    CHECK(WHvCreatePartition(&p));UINT32 count=1;
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    WHV_EXTENDED_VM_EXITS exits={0};exits.X64MsrExit=masked!=3;exits.ExceptionExit=1;
    WHV_X64_MSR_EXIT_BITMAP bitmap={0};bitmap.UnhandledMsrs=masked!=3;
    UINT64 exceptions=UINT64_C(1)<<13;
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeX64MsrExitBitmap,&bitmap,sizeof bitmap));
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExceptionExitBitmap,&exceptions,sizeof exceptions));
    WHV_X64_LOCAL_APIC_EMULATION_MODE apic=WHvX64LocalApicEmulationModeXApic;
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeLocalApicEmulationMode,&apic,sizeof apic));
    if(masked>=2) {
        WHV_X64_CPUID_RESULT2 policy[2];amd_conservative_cpuid(policy);
        CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeCpuidResultList2,policy,sizeof policy));
    } else if(masked) {
        WHV_X64_CPUID_RESULT2 policy={0};policy.Function=0x80000001;
        policy.Mask.Ecx=1u<<9; /* Only OSVW: no vendor/model replacement. */
        CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeCpuidResultList2,&policy,sizeof policy));
    }
    CHECK(WHvSetupPartition(p));CHECK(WHvCreateVirtualProcessor(p,0,0));created=TRUE;
    CHECK(WHvMapGpaRange(p,ram,0,4096,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagExecute));
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterCr0,WHvX64RegisterRip,
        WHvX64RegisterRflags,WHvX64RegisterRax,WHvX64RegisterRbx,WHvX64RegisterRcx,WHvX64RegisterRdx};
    const uint32_t leaves[]={0,1,0x80000001,0x80000007};
    for(unsigned i=0;i<8;i++) {
        WHV_REGISTER_VALUE values[8]={0};
        values[0].Segment.Selector=8;values[0].Segment.Limit=0xffffffff;values[0].Segment.Attributes=0xc09b;
        values[1].Reg64=0x13;values[3].Reg64=2;
        bool cpuid=i<4;uint32_t index=cpuid?leaves[i]:(i==4?0xc0010140:i==5?0xc0010141:i==6?0xc0010015:0xc0010112);
        values[cpuid?4:6].Reg64=index;
        /* OUT is the observation boundary. With local APIC emulation, HLT
         * may suspend internally instead of returning control to the VMM. */
        ram[0]=0x0f;ram[1]=cpuid?0xa2:0x32;ram[2]=0xe6;ram[3]=0xe9;ram[4]=0xf4;
        CHECK(WHvSetVirtualProcessorRegisters(p,0,names,8,values));
        WHV_RUN_VP_EXIT_CONTEXT out;CHECK(WHvRunVirtualProcessor(p,0,&out,sizeof out));
        CHECK(WHvGetVirtualProcessorRegisters(p,0,names,8,values));
        if(cpuid) {
            if(out.ExitReason!=WHvRunVpExitReasonX64IoPortAccess ||
               out.IoPortAccess.PortNumber!=0xe9 || out.VpContext.Rip!=2)goto done;
            uint32_t observed[4];for(unsigned j=0;j<4;j++)observed[j]=(uint32_t)values[j+4].Reg64;
            if(!masked)memcpy(baseline[i],observed,sizeof observed);
            else for(unsigned j=0;j<4;j++) {
                uint32_t expected=baseline[i][j];if(i==2 && j==2)expected&=~(1u<<9);
                if(masked>=2 && i==3 && j==3)expected&=~(1u<<8);
                if(observed[j]!=expected){fputs("Unexpected CPUID change\n",stderr);goto done;}
            }
            printf("masked=%u cpuid=%08x eax=%08x ebx=%08x ecx=%08x edx=%08x\n",
                   masked,index,observed[0],observed[1],observed[2],observed[3]);
        } else {
            if(out.ExitReason==WHvRunVpExitReasonX64MsrAccess) {
                if(out.MsrAccess.MsrNumber!=index || out.MsrAccess.AccessInfo.IsWrite || out.VpContext.Rip!=0)goto done;
                printf("masked=%u rdmsr=%08x unhandled stop rip=0\n",masked,index);
            } else if(out.ExitReason==WHvRunVpExitReasonException && out.VpException.ExceptionType==13) {
                if(out.VpContext.Rip!=0)goto done;
                printf("masked=%u rdmsr=%08x GP stop rip=0\n",masked,index);
            } else if(out.ExitReason==WHvRunVpExitReasonX64IoPortAccess &&
                      out.IoPortAccess.PortNumber==0xe9 && out.VpContext.Rip==2) {
                printf("masked=%u rdmsr=%08x WHP-returned=%08x%08x\n",masked,index,
                       (uint32_t)values[7].Reg64,(uint32_t)values[4].Reg64);
            } else goto done;
        }
    }
    status=0;
done:
    if(created && FAILED(WHvDeleteVirtualProcessor(p,0)))status=1;
    if(p && FAILED(WHvDeletePartition(p)))status=1;
    VirtualFree(ram,0,MEM_RELEASE);return status;
}
int main(void) {
    uint32_t baseline[4][4]={0};
    if(probe(0,baseline) || probe(1,baseline) || probe(2,baseline) || probe(3,baseline))return 1;
    puts("Diagnostic CPUID mask comparison complete; no ChromeOS boot or MSR implementation claimed");
    return 0;
}
