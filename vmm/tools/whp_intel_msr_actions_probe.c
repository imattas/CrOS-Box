/* Isolate read/write action-list support for Intel initialization MSRs.
 * No guest images, disk access, CPUID overrides or successful emulation. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

static int probe(UINT32 index,unsigned mode,bool write) {
    WHV_PARTITION_HANDLE p=NULL;bool vp=false;int status=1;
    uint8_t *ram=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram)return 1;
    ram[0]=0x0f;ram[1]=write?0x30:0x32;ram[2]=0xf4;
    HRESULT hr=S_OK;const char *stage="create partition";
#define TRY(s,c) do {stage=(s);hr=(c);if(FAILED(hr))goto done;}while(0)
    TRY("create partition",WHvCreatePartition(&p));
    UINT32 count=1;
    TRY("count",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    WHV_EXTENDED_VM_EXITS exits={0};exits.X64MsrExit=1;exits.ExceptionExit=1;
    UINT64 exceptions=(1ULL<<6)|(1ULL<<13);
    TRY("exits",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
    TRY("exceptions",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExceptionExitBitmap,&exceptions,sizeof exceptions));
    WHV_MSR_ACTION_ENTRY action={index,
        mode&1?WHvMsrActionExit:WHvMsrActionArchitectureDefault,
        mode&2?WHvMsrActionExit:WHvMsrActionArchitectureDefault,0};
    TRY("action",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeMsrActionList,&action,sizeof action));
    TRY("setup",WHvSetupPartition(p));
    TRY("create VP",WHvCreateVirtualProcessor(p,0,0));vp=true;
    TRY("map",WHvMapGpaRange(p,ram,0,4096,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagExecute));
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterRip,WHvX64RegisterRflags,
        WHvX64RegisterCr0,WHvX64RegisterRcx,WHvX64RegisterRax,WHvX64RegisterRdx};
    WHV_REGISTER_VALUE values[7]={0};
    values[0].Segment.Selector=8;values[0].Segment.Limit=0xffffffff;values[0].Segment.Attributes=0xc09b;
    values[2].Reg64=2;values[3].Reg64=0x11;values[4].Reg64=index;
    TRY("registers",WHvSetVirtualProcessorRegisters(p,0,names,7,values));
    WHV_RUN_VP_EXIT_CONTEXT out;
    TRY("run",WHvRunVirtualProcessor(p,0,&out,sizeof out));
    printf("msr=%08x mode=%u write=%u exit=%08x rip=%llx",index,mode,(unsigned)write,
        out.ExitReason,(unsigned long long)out.VpContext.Rip);
    if(out.ExitReason==WHvRunVpExitReasonX64MsrAccess)
        printf(" intercepted=%08x direction=%u",out.MsrAccess.MsrNumber,out.MsrAccess.AccessInfo.IsWrite);
    if(out.ExitReason==WHvRunVpExitReasonException)
        printf(" vector=%u error=%x",out.VpException.ExceptionType,out.VpException.ErrorCode);
    puts("");
    /* A successful probe requires the requested instruction to actually exit. */
    if(out.ExitReason==WHvRunVpExitReasonX64MsrAccess && out.MsrAccess.MsrNumber==index &&
        out.MsrAccess.AccessInfo.IsWrite==write && out.VpContext.Rip==0)status=0;
done:
    printf("result msr=%08x mode=%u write=%u stage=%s HRESULT=%08lx success=%u\n",
        index,mode,(unsigned)write,stage,(unsigned long)hr,(unsigned)(status==0));
    if(vp && FAILED(WHvDeleteVirtualProcessor(p,0)))status=1;
    if(p && FAILED(WHvDeletePartition(p)))status=1;
    VirtualFree(ram,0,MEM_RELEASE);return status;
#undef TRY
}
int main(void) {
    setvbuf(stdout,NULL,_IONBF,0);
    const UINT32 indices[]={0xdeadbeef,0x1a0,0x8b};int failed=0;
    for(unsigned i=0;i<3;i++)for(unsigned mode=1;mode<=3;mode++) {
        if(mode&1)failed|=probe(indices[i],mode,false);
        if(mode&2)failed|=probe(indices[i],mode,true);
    }
    return failed;
}
