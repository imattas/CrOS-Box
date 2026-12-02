/* Execute real guest loads/stores against independently protected GPA pages.
 * This tests the host primitive needed for AMD RdDram/WrDram routing; it does
 * not claim that the firmware MSR model is connected to these mappings. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CHECK(call) do { HRESULT hr=(call); if(FAILED(hr)) { \
    fprintf(stderr,"%s: HRESULT 0x%08lx\n",#call,(unsigned long)hr);return 1; } } while(0)

int main(void) {
    WHV_PARTITION_HANDLE partition;
    CHECK(WHvCreatePartition(&partition));
    UINT32 count=1;
    CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    CHECK(WHvSetupPartition(partition));
    uint8_t *ram=VirtualAlloc(NULL,0x3000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(ram);
    CHECK(WHvMapGpaRange(partition,ram,0,0x3000,
          WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    CHECK(WHvCreateVirtualProcessor(partition,0,0));
    /* Keep one partition and replace its data mapping repeatedly. This checks
     * permission revocation as well as initial mapping permissions. */
    const unsigned masks[]={7,1,7,2,7,0,7,3};
    for(unsigned case_no=0;case_no<sizeof masks/sizeof masks[0];case_no++) {
        unsigned mask=masks[case_no];
        unsigned effective=mask;
        HRESULT mapped=mask?WHvMapGpaRange(partition,ram+0x2000,0x2000,0x1000,(WHV_MAP_GPA_RANGE_FLAGS)mask):
                            WHvUnmapGpaRange(partition,0x2000,0x1000);
        if(mask==2 && mapped==E_INVALIDARG) {
            /* This host rejects write-only mappings. Confirm that unmapping
             * traps BOTH directions, which permits a software dispatcher to
             * route reads to MMIO and writes to DRAM independently. */
            puts("WHP rejects write-only mappings; testing explicit unmap fallback");
            CHECK(WHvUnmapGpaRange(partition,0x2000,0x1000));
            effective=0;
        } else CHECK(mapped);
        for(unsigned access=0;access<3;access++) {
            bool write=access==1,execute=access==2;
            const uint8_t read_code[]={0xa0,0x00,0x20,0xe6,0x80};
            const uint8_t write_code[]={0xc6,0x06,0x00,0x20,0x5a,0xe6,0x80};
            memcpy(ram+0x1000,write?write_code:read_code,write?sizeof write_code:sizeof read_code);
            ram[0x2000]=execute?0xe6:0xa5;ram[0x2001]=0x80;
            WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterDs,WHvX64RegisterRip,WHvX64RegisterRflags};
            WHV_REGISTER_VALUE values[4]={0};
            values[0].Segment.Limit=values[1].Segment.Limit=0xffff;
            values[0].Segment.Attributes=0x9b;values[1].Segment.Attributes=0x93;
            values[2].Reg64=execute?0x2000:0x1000;values[3].Reg64=2;
            CHECK(WHvSetVirtualProcessorRegisters(partition,0,names,4,values));
            WHV_RUN_VP_EXIT_CONTEXT exit;
            CHECK(WHvRunVirtualProcessor(partition,0,&exit,sizeof exit));
            bool allowed=(effective&(1u<<access))!=0;
            printf("GPA permissions=%u %s exit=0x%x\n",mask,execute?"execute":write?"write":"read",exit.ExitReason);
            if(allowed) {
                assert(exit.ExitReason==WHvRunVpExitReasonX64IoPortAccess);
                assert(exit.IoPortAccess.PortNumber==0x80 && exit.IoPortAccess.AccessInfo.IsWrite);
                if(write)assert(ram[0x2000]==0x5a);
                else if(!execute) {
                    WHV_REGISTER_NAME name=WHvX64RegisterRax;WHV_REGISTER_VALUE value;
                    CHECK(WHvGetVirtualProcessorRegisters(partition,0,&name,1,&value));
                    assert((value.Reg64&255)==0xa5);
                }
            } else {
                assert(exit.ExitReason==WHvRunVpExitReasonMemoryAccess);
                assert(exit.MemoryAccess.Gpa==0x2000);
                assert(exit.MemoryAccess.AccessInfo.AccessType==access);
                assert(ram[0x2000]==(execute?0xe6:0xa5));
            }
        }
    }
    CHECK(WHvDeleteVirtualProcessor(partition,0));
    CHECK(WHvDeletePartition(partition));
    VirtualFree(ram,0,MEM_RELEASE);
    puts("WHP independent read/write mappings and permission replacement passed");
    return 0;
}
