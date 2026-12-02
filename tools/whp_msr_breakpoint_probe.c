/* Diagnostic only: address-specific WRMSR observation with TF clear.
 * No guest images, instruction patches, MSR service or Intel profile.
 * Run under an external process timeout. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define TRY(c) do { HRESULT h=(c); if(FAILED(h)){fprintf(stderr,"%s: %08lx\n",#c,(unsigned long)h);goto done;} }while(0)
static int probe(unsigned enabled) {
    WHV_PARTITION_HANDLE p=NULL;int vp=0,status=1;
    uint8_t *ram=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram)return 1;
    /* MOV ECX,8Bh; MOV EAX,0; MOV EDX,12345678h; POPFD; WRMSR; HLT. */
    const uint8_t code[]={0xb9,0x8b,0,0,0,0xb8,0,0,0,0,0xba,0x78,0x56,0x34,0x12,0x9d,0x0f,0x30,0xf4};
    memcpy(ram,code,sizeof code);uint32_t flags=2;memcpy(ram+0x800,&flags,4);
    TRY(WHvCreatePartition(&p));UINT32 count=1;
    TRY(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    WHV_EXTENDED_VM_EXITS exits={0};exits.ExceptionExit=1;
    UINT64 bitmap=(1ULL<<1)|(1ULL<<6)|(1ULL<<13);
    TRY(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
    TRY(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExceptionExitBitmap,&bitmap,sizeof bitmap));
    TRY(WHvSetupPartition(p));TRY(WHvCreateVirtualProcessor(p,0,0));vp=1;
    TRY(WHvMapGpaRange(p,ram,0,4096,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterSs,WHvX64RegisterCr0,
        WHvX64RegisterRip,WHvX64RegisterRsp,WHvX64RegisterRflags,
        WHvX64RegisterRcx,WHvX64RegisterRax,WHvX64RegisterRdx,
        WHvX64RegisterDr0,WHvX64RegisterDr6,WHvX64RegisterDr7};
    WHV_REGISTER_VALUE regs[12]={0};
    regs[0].Segment.Selector=8;regs[0].Segment.Limit=0xffffffff;regs[0].Segment.Attributes=0xc09b;
    regs[1].Segment.Selector=16;regs[1].Segment.Limit=0xffffffff;regs[1].Segment.Attributes=0xc093;
    regs[2].Reg64=0x11;regs[4].Reg64=0x800;regs[5].Reg64=2;
    regs[9].Reg64=16;regs[10].Reg64=0xffff0ff0;regs[11].Reg64=0x400|enabled;
    TRY(WHvSetVirtualProcessorRegisters(p,0,names,12,regs));
    WHV_RUN_VP_EXIT_CONTEXT out;
    TRY(WHvRunVirtualProcessor(p,0,&out,sizeof out));
    TRY(WHvGetVirtualProcessorRegisters(p,0,names,12,regs));
    printf("enabled=%u exit=%x rip=%llx flags=%llx dr6=%llx dr7=%llx vector=%u\n",
        enabled,out.ExitReason,(unsigned long long)regs[3].Reg64,(unsigned long long)regs[5].Reg64,
        (unsigned long long)regs[10].Reg64,(unsigned long long)regs[11].Reg64,
        out.ExitReason==WHvRunVpExitReasonException?out.VpException.ExceptionType:255u);
    if(memcmp(ram,code,sizeof code) || regs[4].Reg64!=0x804 || (regs[5].Reg64&0x100) ||
       regs[6].Reg64!=0x8b || regs[7].Reg64 || regs[8].Reg64!=0x12345678)goto done;
    if(enabled) {
        if(out.ExitReason!=WHvRunVpExitReasonException || out.VpException.ExceptionType!=1 ||
           regs[3].Reg64!=16 || !(regs[10].Reg64&1))goto done;
    } else if(out.ExitReason!=WHvRunVpExitReasonX64Halt || regs[3].Reg64!=sizeof code)goto done;
    status=0;
done:
    if(vp && FAILED(WHvDeleteVirtualProcessor(p,0)))status=1;
    if(p && FAILED(WHvDeletePartition(p)))status=1;
    VirtualFree(ram,0,MEM_RELEASE);return status;
}
int main(void){setvbuf(stdout,NULL,_IONBF,0);int a=probe(0),b=probe(1);return a|b;}
