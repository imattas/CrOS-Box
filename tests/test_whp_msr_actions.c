/* Establish which MSRs WHP actually permits the VMM to intercept. Acceptance
 * by SetPartitionProperty alone is insufficient: SetupPartition can reject it.
 * This is a capability test, not a claim of firmware MSR compatibility. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define CHECK(call) do { HRESULT hr=(call); if(FAILED(hr)) { \
    fprintf(stderr,"%s: HRESULT 0x%08lx\n",#call,(unsigned long)hr);return 1; } } while(0)

int main(void) {
    const uint32_t indices[]={0xdeadbeef,0x250,0x258,0x259,0x268,0x269,0x26a,
        0x26b,0x26c,0x26d,0x26e,0x26f,0x2ff,0xc0010010,0xc0010015,0xc0010016,0xc0010017,
        0xc0010018,0xc0010019,0xc001001a};
    uint8_t *ram=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(ram);
    unsigned unavailable=0;
    for(unsigned i=0;i<sizeof indices/sizeof indices[0];i++) {
        WHV_PARTITION_HANDLE partition;
        CHECK(WHvCreatePartition(&partition));
        UINT32 count=1;
        CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
        WHV_EXTENDED_VM_EXITS exits={0};exits.X64MsrExit=1;
        CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
        WHV_MSR_ACTION_ENTRY action={indices[i],WHvMsrActionExit,WHvMsrActionExit,0};
        CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeMsrActionList,&action,sizeof action));
        HRESULT setup=WHvSetupPartition(partition);
        if(setup==(HRESULT)0xc0350006) {
            /* HV_STATUS_INVALID_PARAMETER, observed only at setup. Do not
             * mistake it for successful interception or disable other checks. */
            assert(i!=0);unavailable++;
            printf("MSR 0x%08x: interception unavailable (setup 0xc0350006)\n",indices[i]);
            CHECK(WHvDeletePartition(partition));continue;
        }
        CHECK(setup);
        CHECK(WHvMapGpaRange(partition,ram,0,4096,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagExecute));
        CHECK(WHvCreateVirtualProcessor(partition,0,0));
        for(unsigned write=0;write<2;write++) {
            /* RDMSR/WRMSR must exit before WHP handles the register itself. */
            ram[0]=0x0f;ram[1]=write?0x30:0x32;
            WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterRip,WHvX64RegisterRflags,
                WHvX64RegisterRcx,WHvX64RegisterRax,WHvX64RegisterRdx};
            WHV_REGISTER_VALUE values[6]={0};
            values[0].Segment.Limit=0xffff;values[0].Segment.Attributes=0x9b;
            values[2].Reg64=2;values[3].Reg64=indices[i];
            CHECK(WHvSetVirtualProcessorRegisters(partition,0,names,6,values));
            WHV_RUN_VP_EXIT_CONTEXT exit;
            CHECK(WHvRunVirtualProcessor(partition,0,&exit,sizeof exit));
            assert(exit.ExitReason==WHvRunVpExitReasonX64MsrAccess);
            assert(exit.MsrAccess.MsrNumber==indices[i]);
            assert(exit.MsrAccess.AccessInfo.IsWrite==write);
            assert(exit.VpContext.Rip==0);
        }
        printf("MSR 0x%08x: read/write interception executed\n",indices[i]);
        CHECK(WHvDeleteVirtualProcessor(partition,0));CHECK(WHvDeletePartition(partition));
    }
    VirtualFree(ram,0,MEM_RELEASE);
    printf("WHP MSR capability probe passed; %u required registers unavailable\n",unavailable);
    return 0;
}
