/* Diagnostic only: determine whether TF/#DB exposes a native-handled WRMSR
 * boundary, and whether guest POPFD can defeat that observation. No emulation,
 * guest image, disk, or production backend changes. Run with an external timeout. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static int probe(unsigned clears_tf) {
    WHV_PARTITION_HANDLE p=NULL;bool vp=false;int rc=1;
    uint8_t *ram=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram)return 1;
    /* MOV ECX,8Bh; MOV EAX,0; MOV EDX,12345678h; [POPFD]; WRMSR; HLT. */
    const uint8_t code[]={0xb9,0x8b,0,0,0,0xb8,0,0,0,0,0xba,0x78,0x56,0x34,0x12,0x0f,0x30,0xf4};
    memcpy(ram,code,sizeof code);
    if(clears_tf){ram[15]=0x9d;memcpy(ram+16,code+15,3);}
    const uint32_t flags=2;memcpy(ram+0x800,&flags,4);
    HRESULT hr=S_OK;const char *stage="create";
#define TRY(s,c) do {stage=(s);hr=(c);if(FAILED(hr))goto done;}while(0)
    TRY("create",WHvCreatePartition(&p));
    UINT32 count=1;WHV_EXTENDED_VM_EXITS exits={0};exits.ExceptionExit=1;
    UINT64 bitmap=(1ULL<<1)|(1ULL<<6)|(1ULL<<13);
    TRY("count",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    TRY("exits",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
    TRY("bitmap",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExceptionExitBitmap,&bitmap,sizeof bitmap));
    TRY("setup",WHvSetupPartition(p));
    TRY("map",WHvMapGpaRange(p,ram,0,4096,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    TRY("VP",WHvCreateVirtualProcessor(p,0,0));vp=true;
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterSs,WHvX64RegisterCr0,
        WHvX64RegisterRip,WHvX64RegisterRsp,WHvX64RegisterRflags,
        WHvX64RegisterRcx,WHvX64RegisterRax,WHvX64RegisterRdx};
    WHV_REGISTER_VALUE regs[9]={0};
    regs[0].Segment.Selector=8;regs[0].Segment.Limit=0xffffffff;regs[0].Segment.Attributes=0xc09b;
    regs[1].Segment.Selector=16;regs[1].Segment.Limit=0xffffffff;regs[1].Segment.Attributes=0xc093;
    regs[2].Reg64=0x11;regs[4].Reg64=0x800;regs[5].Reg64=0x102;
    TRY("registers",WHvSetVirtualProcessorRegisters(p,0,names,9,regs));
    for(unsigned step=0;step<5;step++) {
        WHV_RUN_VP_EXIT_CONTEXT out;
        TRY("run",WHvRunVirtualProcessor(p,0,&out,sizeof out));
        TRY("read registers",WHvGetVirtualProcessorRegisters(p,0,names,9,regs));
        printf("clear_tf=%u step=%u exit=%x rip=%llx flags=%llx vector=%u ecx=%llx edx:eax=%llx:%llx\n",
            clears_tf,step,out.ExitReason,(unsigned long long)regs[3].Reg64,
            (unsigned long long)regs[5].Reg64,
            out.ExitReason==WHvRunVpExitReasonException?out.VpException.ExceptionType:255u,
            (unsigned long long)regs[6].Reg64,(unsigned long long)regs[8].Reg64,(unsigned long long)regs[7].Reg64);
        if(step<3) {
            if(out.ExitReason!=WHvRunVpExitReasonException || out.VpException.ExceptionType!=1 ||
               regs[3].Reg64!=(step+1)*5)goto done;
            if(step==2 && (regs[6].Reg64!=0x8b || regs[7].Reg64!=0 || regs[8].Reg64!=0x12345678))goto done;
            if(step==2 && !clears_tf){rc=0;puts("WRMSR boundary observed; stopped before execution");break;}
        } else if(step==3) {
            /* POPFD itself can trap using its incoming TF. Record that final
             * boundary, but deliberately do not force TF back into guest state. */
            if(out.ExitReason!=WHvRunVpExitReasonException || out.VpException.ExceptionType!=1 ||
               regs[3].Reg64!=16 || (regs[5].Reg64&0x100))goto done;
        } else {
            if(out.ExitReason!=WHvRunVpExitReasonX64Halt || regs[3].Reg64!=19)goto done;
            rc=0;puts("POPFD cleared tracing; WRMSR ran natively without a subsequent #DB");
        }
    }
done:
    printf("result clear_tf=%u stage=%s hr=%08lx classified=%u\n",clears_tf,stage,(unsigned long)hr,rc==0);
    if(vp && FAILED(WHvDeleteVirtualProcessor(p,0)))rc=1;
    if(p && FAILED(WHvDeletePartition(p)))rc=1;
    VirtualFree(ram,0,MEM_RELEASE);return rc;
#undef TRY
}
int main(void){setvbuf(stdout,NULL,_IONBF,0);int a=probe(0),b=probe(1);return a|b;}
