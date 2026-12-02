/* Observe instructions affected by HWCR without supplying an HWCR value.
 * Each case uses a fresh VP and must be run with an external process timeout.
 * Completion proves instruction acceptance only, not cache/monitor semantics. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);
    struct instruction {const char *name;uint8_t bytes[3];unsigned length;};
    const struct instruction cases[]={
        {"monitor",{0x0f,0x01,0xc8},3},{"mwait",{0x0f,0x01,0xc9},3},
        {"monitorx",{0x0f,0x01,0xfa},3},{"mwaitx",{0x0f,0x01,0xfb},3},
        {"invd",{0x0f,0x08,0},2},{"wbinvd",{0x0f,0x09,0},2}};
    const struct instruction *c=NULL;
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++)
        if(argc==2 && !strcmp(argv[1],cases[i].name))c=&cases[i];
    if(!c){fputs("Select monitor, mwait, monitorx, mwaitx, invd or wbinvd\n",stderr);return 2;}
    WHV_PARTITION_HANDLE p=NULL;bool vp=false;int rc=1;
    uint8_t *ram=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram)return 1;
    memcpy(ram,c->bytes,c->length);ram[c->length]=0xf4;
    HRESULT hr=S_OK;const char *stage="create";
#define TRY(s,call) do{stage=(s);hr=(call);if(FAILED(hr))goto done;}while(0)
    TRY("create",WHvCreatePartition(&p));
    UINT32 count=1;WHV_EXTENDED_VM_EXITS exits={0};exits.ExceptionExit=1;
    UINT64 exceptions=(1ULL<<6)|(1ULL<<13);
    TRY("count",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    TRY("exits",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
    TRY("exceptions",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExceptionExitBitmap,&exceptions,sizeof exceptions));
    TRY("setup",WHvSetupPartition(p));
    TRY("map",WHvMapGpaRange(p,ram,0,4096,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    TRY("VP",WHvCreateVirtualProcessor(p,0,0));vp=true;
    WHV_CPUID_OUTPUT basic,extended;
    TRY("CPUID 1",WHvGetVirtualProcessorCpuidOutput(p,0,1,0,&basic));
    TRY("CPUID extended",WHvGetVirtualProcessorCpuidOutput(p,0,0x80000001,0,&extended));
    printf("case=%s cpuid_signature=%08x monitor=%u mwait_extended=%u\n",c->name,
        basic.Eax,(basic.Ecx>>3)&1,(extended.Ecx>>29)&1);
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterSs,WHvX64RegisterDs,
        WHvX64RegisterCr0,WHvX64RegisterRip,WHvX64RegisterRflags,
        WHvX64RegisterRax,WHvX64RegisterRcx,WHvX64RegisterRdx,WHvX64RegisterRbx};
    WHV_REGISTER_VALUE regs[10]={0};
    regs[0].Segment.Selector=8;regs[0].Segment.Limit=0xffffffff;regs[0].Segment.Attributes=0xc09b;
    regs[1].Segment.Selector=16;regs[1].Segment.Limit=0xffffffff;regs[1].Segment.Attributes=0xc093;
    regs[2]=regs[1];regs[3].Reg64=0x11;regs[5].Reg64=2;
    /* MONITOR addresses mapped RAM. MWAIT uses zero hint/extension controls.
     * Wait cases intentionally have no preceding monitor or wake event. */
    regs[6].Reg64=(!strcmp(c->name,"monitor") || !strcmp(c->name,"monitorx"))?0x800:0;
    TRY("registers",WHvSetVirtualProcessorRegisters(p,0,names,10,regs));
    WHV_RUN_VP_EXIT_CONTEXT out;
    TRY("run",WHvRunVirtualProcessor(p,0,&out,sizeof out));
    printf("exit=%x rip=%llx",out.ExitReason,(unsigned long long)out.VpContext.Rip);
    if(out.ExitReason==WHvRunVpExitReasonException){
        printf(" vector=%u error_valid=%u error=%x",out.VpException.ExceptionType,
            out.VpException.ExceptionInfo.ErrorCodeValid,out.VpException.ErrorCode);
        if(out.VpContext.Rip==0 &&
           (out.VpException.ExceptionType==6 || out.VpException.ExceptionType==13))rc=0;
    }else if(out.ExitReason==WHvRunVpExitReasonX64Halt && out.VpContext.Rip==c->length+1)rc=0;
    putchar('\n');
done:
    printf("stage=%s hr=%08lx classified=%u\n",stage,(unsigned long)hr,rc==0);
    if(vp && FAILED(WHvDeleteVirtualProcessor(p,0)))rc=1;
    if(p && FAILED(WHvDeletePartition(p)))rc=1;
    VirtualFree(ram,0,MEM_RELEASE);return rc;
#undef TRY
}
