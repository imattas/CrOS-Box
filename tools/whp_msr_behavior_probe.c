/* Host capability experiment, not an Intel CPU implementation. No guest images
 * or disks are opened. Each case has a fresh VP; faults are observed, not fixed. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
struct run { WHV_PARTITION_HANDLE partition; WHV_RUN_VP_EXIT_CONTEXT result; HRESULT hr; };
static DWORD WINAPI execute(void *arg) {
    struct run *r=arg;
    r->hr=WHvRunVirtualProcessor(r->partition,0,&r->result,sizeof r->result);
    return 0;
}
#define TRY(call) do { hr=(call); if(FAILED(hr)) { fprintf(stderr,"%s: %08lx\n",#call,(unsigned long)hr);goto done; } } while(0)
static int probe(uint32_t index,unsigned operation,bool bitmap_mode) {
    struct run r={0}; bool vp=false; int status=1; HRESULT hr=S_OK;
    uint8_t *ram=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram)return 1;
    /* 32-bit protected mode: read; write zero; zero/CPUID(1)/read;
     * or nonzero signature write/read with and without CPUID(1). */
    const uint8_t sequence[]={0x0f,0x30,0xb8,1,0,0,0,0x0f,0xa2,
        0xb9,0x8b,0,0,0,0x0f,0x32,0xf4};
    const uint8_t without_cpuid[]={0x0f,0x30,0xb9,0x8b,0,0,0,0x0f,0x32,0xf4};
    unsigned halt=2,read_offset=0;
    if(operation==2 || operation==4) { memcpy(ram,sequence,sizeof sequence);halt=sizeof sequence-1;read_offset=14; }
    else if(operation==3) { memcpy(ram,without_cpuid,sizeof without_cpuid);halt=sizeof without_cpuid-1;read_offset=7; }
    else { ram[0]=0x0f;ram[1]=operation?0x30:0x32;ram[2]=0xf4; }
    TRY(WHvCreatePartition(&r.partition));
    UINT32 count=1;TRY(WHvSetPartitionProperty(r.partition,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    WHV_EXTENDED_VM_EXITS exits={0};exits.ExceptionExit=1;exits.X64MsrExit=bitmap_mode;
    TRY(WHvSetPartitionProperty(r.partition,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
    UINT64 exceptions=(1ULL<<13)|(1ULL<<6);
    TRY(WHvSetPartitionProperty(r.partition,WHvPartitionPropertyCodeExceptionExitBitmap,&exceptions,sizeof exceptions));
    if(bitmap_mode) {
        WHV_X64_MSR_EXIT_BITMAP bitmap={0};bitmap.MiscEnableMsrRead=1;bitmap.McUpdatePatchLevelMsrRead=1;
        TRY(WHvSetPartitionProperty(r.partition,WHvPartitionPropertyCodeX64MsrExitBitmap,&bitmap,sizeof bitmap));
    }
    TRY(WHvSetupPartition(r.partition));
    TRY(WHvMapGpaRange(r.partition,ram,0,4096,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagExecute));
    TRY(WHvCreateVirtualProcessor(r.partition,0,0));vp=true;
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterRip,WHvX64RegisterRflags,
        WHvX64RegisterRcx,WHvX64RegisterRax,WHvX64RegisterRdx,WHvX64RegisterCr0};
    WHV_REGISTER_VALUE values[7]={0};
    values[0].Segment.Limit=0xffffffff;values[0].Segment.Attributes=0xc09b;
    values[0].Segment.Selector=8;values[2].Reg64=2;values[3].Reg64=index;values[6].Reg64=0x11;
    if(operation>=3)values[5].Reg64=0x12345678; /* Not a loaded microcode revision. */
    TRY(WHvSetVirtualProcessorRegisters(r.partition,0,names,7,values));
    HANDLE worker=CreateThread(NULL,0,execute,&r,0,NULL);
    if(!worker)goto done;
    DWORD wait=WaitForSingleObject(worker,2000);
    if(wait!=WAIT_OBJECT_0) {
        WHvCancelRunVirtualProcessor(r.partition,0,0);
        /* Never release partition or stack state while worker is still live. */
        WaitForSingleObject(worker,INFINITE);CloseHandle(worker);
        fprintf(stderr,"MSR probe exceeded deadline\n");goto done;
    }
    CloseHandle(worker);TRY(r.hr);
    TRY(WHvGetVirtualProcessorRegisters(r.partition,0,names,7,values));
    printf("mode=%s msr=%08x operation=%u exit=%08x rip=%llx eax=%08x edx=%08x",
        bitmap_mode?"read-bitmap":"default",index,operation,r.result.ExitReason,
        (unsigned long long)r.result.VpContext.Rip,(unsigned)values[4].Reg64,(unsigned)values[5].Reg64);
    if(r.result.ExitReason==WHvRunVpExitReasonException)
        printf(" exception=%u error=%x",r.result.VpException.ExceptionType,r.result.VpException.ErrorCode);
    if(r.result.ExitReason==WHvRunVpExitReasonX64MsrAccess)
        printf(" intercepted=%08x write=%u",r.result.MsrAccess.MsrNumber,r.result.MsrAccess.AccessInfo.IsWrite);
    puts("");
    if(r.result.ExitReason==WHvRunVpExitReasonX64Halt && r.result.VpContext.Rip==halt+1)status=0;
    else if(r.result.ExitReason==WHvRunVpExitReasonException &&
            r.result.VpException.ExceptionType==13 && r.result.VpException.ErrorCode==0 &&
            r.result.VpContext.Rip==0)status=0;
    else if(r.result.ExitReason==WHvRunVpExitReasonX64MsrAccess &&
            r.result.MsrAccess.MsrNumber==index &&
            r.result.MsrAccess.AccessInfo.IsWrite==(operation==1) &&
            r.result.VpContext.Rip==read_offset)status=0;
    else fprintf(stderr,"Unexpected probe outcome\n");
done:
    if(vp && FAILED(WHvDeleteVirtualProcessor(r.partition,0)))status=1;
    if(r.partition && FAILED(WHvDeletePartition(r.partition)))status=1;
    VirtualFree(ram,0,MEM_RELEASE);return status;
}
int main(int argc,char **argv) {
    setvbuf(stdout,NULL,_IONBF,0);
    if(argc==2 && !strcmp(argv[1],"--pstate-read")) {
        /* AMD 56713 rev 3.05, pp. 208-210: current limit, control, status,
         * and P0-P7 definitions. Observe native reads only. In particular,
         * do not reuse the default mode's zero writes on power controls.
         * Completion classifies the transport; it does not prove P0/TSC
         * consistency or applicability of this manual to the host stepping. */
        for(uint32_t index=0xc0010061;index<=0xc001006b;index++)
            if(probe(index,0,false))return 1;
        return 0;
    }
    if(argc!=1) {
        fputs("Usage: whp-msr-behavior-probe [--pstate-read]\n",stderr);
        return 2;
    }
    const uint32_t indices[]={0x1a0,0x8b,0xc0010015,0xdeadbeef};
    for(unsigned mode=0;mode<2;mode++) {
        for(unsigned i=0;i<4;i++)for(unsigned op=0;op<2;op++)
            if(probe(indices[i],op,mode!=0))return 1;
        if(probe(0x8b,2,mode!=0))return 1;
        if(probe(0x8b,3,mode!=0))return 1;
        if(probe(0x8b,4,mode!=0))return 1;
    }
    return 0;
}
