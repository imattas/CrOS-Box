/* Observe native CPUID privilege behavior without emulating HWCR.
 * Run each CPL in a fresh partition with an external process timeout.
 * INT3 marks completion; no CPUID exit or result substitution is enabled. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);
    if(argc!=3 || (strcmp(argv[1],"0") && strcmp(argv[1],"3")) ||
       (strcmp(argv[2],"cpuid") && strcmp(argv[2],"cli")))return 2;
    bool privileged=!strcmp(argv[2],"cli");
    unsigned cpl=(unsigned)(argv[1][0]-'0');
    const uint8_t code[]={0xb8,1,0,0,0,0x0f,0xa2,0xcc}; /* MOV EAX,1; CPUID; INT3 */
    WHV_PARTITION_HANDLE p=NULL;bool vp=false;int rc=1;
    uint8_t *ram=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram)return 1;
    memcpy(ram,code,sizeof code);
    if(privileged){ram[7]=0xfa;ram[8]=0xcc;} /* CLI at IOPL0 tests CPL enforcement. */
    HRESULT hr=S_OK;const char *stage="create";
#define TRY(s,call) do{stage=(s);hr=(call);if(FAILED(hr))goto done;}while(0)
    TRY("create",WHvCreatePartition(&p));
    UINT32 count=1;WHV_EXTENDED_VM_EXITS exits={0};exits.ExceptionExit=1;
    UINT64 exceptions=(1ULL<<3)|(1ULL<<6)|(1ULL<<13);
    TRY("count",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    TRY("exits",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
    TRY("exceptions",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExceptionExitBitmap,&exceptions,sizeof exceptions));
    TRY("setup",WHvSetupPartition(p));
    TRY("map",WHvMapGpaRange(p,ram,0,4096,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    TRY("VP",WHvCreateVirtualProcessor(p,0,0));vp=true;
    WHV_CPUID_OUTPUT basic,extended;
    TRY("CPUID 1",WHvGetVirtualProcessorCpuidOutput(p,0,1,0,&basic));
    TRY("CPUID extended",WHvGetVirtualProcessorCpuidOutput(p,0,0x80000001,0,&extended));
    printf("case=%s requested_cpl=%u native_signature=%08x\n",argv[2],cpl,basic.Eax);
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterSs,WHvX64RegisterDs,
        WHvX64RegisterCr0,WHvX64RegisterRip,WHvX64RegisterRflags,
        WHvX64RegisterRax,WHvX64RegisterRcx,WHvX64RegisterRdx,WHvX64RegisterRbx};
    WHV_REGISTER_VALUE regs[10]={0};
    regs[0].Segment.Selector=(UINT16)(8|cpl);regs[0].Segment.Limit=0xffffffff;regs[0].Segment.Attributes=(UINT16)(0xc09b|(cpl<<5));
    regs[1].Segment.Selector=(UINT16)(16|cpl);regs[1].Segment.Limit=0xffffffff;regs[1].Segment.Attributes=(UINT16)(0xc093|(cpl<<5));
    regs[2]=regs[1];regs[3].Reg64=0x11;regs[5].Reg64=2;
    TRY("registers",WHvSetVirtualProcessorRegisters(p,0,names,10,regs));
    WHV_RUN_VP_EXIT_CONTEXT out;
    TRY("run",WHvRunVirtualProcessor(p,0,&out,sizeof out));
    TRY("read registers",WHvGetVirtualProcessorRegisters(p,0,names,10,regs));
    printf("exit=%x rip=%llx cpl=%u signature=%08x",out.ExitReason,
        (unsigned long long)out.VpContext.Rip,out.VpContext.ExecutionState.Cpl,(unsigned)regs[6].Reg64);
    if(out.ExitReason==WHvRunVpExitReasonException){
        printf(" vector=%u error_valid=%u error=%x",out.VpException.ExceptionType,
            out.VpException.ExceptionInfo.ErrorCodeValid,out.VpException.ErrorCode);
        bool gp=privileged && cpl==3;
        if(out.VpContext.ExecutionState.Cpl==cpl && out.VpException.ExceptionType==(gp?13:3) &&
           out.VpContext.Rip==(privileged && !gp?8u:7u) && (uint32_t)regs[6].Reg64==basic.Eax &&
           out.VpException.ExceptionInfo.ErrorCodeValid==gp && (!gp || !out.VpException.ErrorCode))rc=0;
    }
    putchar('\n');
done:
    printf("stage=%s hr=%08lx classified=%u\n",stage,(unsigned long)hr,rc==0);
    if(vp && FAILED(WHvDeleteVirtualProcessor(p,0)))rc=1;
    if(p && FAILED(WHvDeletePartition(p)))rc=1;
    VirtualFree(ram,0,MEM_RELEASE);return rc;
#undef TRY
}
