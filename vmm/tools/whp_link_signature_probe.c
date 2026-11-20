/* Isolated original kernel instruction slice, NOT kernel boot or Intel emulation.
 * Wrapper supplies a hash-checked original page. External timeout required. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define TRY(c) do {HRESULT h=(c);if(FAILED(h)){fprintf(stderr,"%s: %08lx\n",#c,(unsigned long)h);goto done;}}while(0)
int main(int argc,char **argv) {
    if(argc!=2 && (argc!=3 || strcmp(argv[2],"--callback-entry")))return 2;
    const int callback=argc==3;
    int status=1,vp=0;WHV_PARTITION_HANDLE p=NULL;
    uint8_t *ram=VirtualAlloc(NULL,0x7000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram)return 1;
    uint8_t original[4096];FILE *f=fopen(argv[1],"rb");
    if(!f){VirtualFree(ram,0,MEM_RELEASE);return 1;}
    size_t n=fread(original,1,sizeof original,f);int tail=fgetc(f);fclose(f);
    if(n!=sizeof original || tail!=EOF)goto done;
    memcpy(ram+0x4000,original,4096);
    const uint64_t entry=callback?UINT64_C(0xffffffff8154d1b0):UINT64_C(0xffffffff8154d23b);
    const uint64_t stop=callback?UINT64_C(0xffffffff8154d1cc):UINT64_C(0xffffffff8154d246);
    /* Four-level translation of the original high virtual page to GPA 4000h. */
    const unsigned shifts[]={39,30,21,12};
    for(unsigned i=0;i<4;i++) {
        uint64_t value=(uint64_t)(i+1)*0x1000+3;
        memcpy(ram+i*0x1000+((entry>>shifts[i])&511)*8,&value,8);
    }
    /* Adjacent synthetic data and stack pages, never executable. The original
     * prefix reads only cpuinfo bytes 0 (family) and 2 (model) before RDMSR. */
    for(unsigned i=1;i<=2;i++) {
        uint64_t value=0x4003+(uint64_t)i*0x1000;
        memcpy(ram+0x3000+(((entry>>12)&511)+i)*8,&value,8);
    }
    ram[0x5000]=6;ram[0x5002]=0x3a;
    TRY(WHvCreatePartition(&p));UINT32 count=1;
    TRY(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    WHV_EXTENDED_VM_EXITS exits={0};exits.ExceptionExit=1;
    UINT64 bitmap=(1ULL<<1)|(1ULL<<6)|(1ULL<<13)|(1ULL<<14);
    TRY(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
    TRY(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExceptionExitBitmap,&bitmap,sizeof bitmap));
    TRY(WHvSetupPartition(p));TRY(WHvCreateVirtualProcessor(p,0,0));vp=1;
    TRY(WHvMapGpaRange(p,ram,0,0x4000,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite));
    TRY(WHvMapGpaRange(p,ram+0x4000,0x4000,4096,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagExecute));
    TRY(WHvMapGpaRange(p,ram+0x5000,0x5000,8192,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite));
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterCr0,WHvX64RegisterCr3,
        WHvX64RegisterCr4,WHvX64RegisterEfer,WHvX64RegisterRip,WHvX64RegisterRflags,
        WHvX64RegisterRax,WHvX64RegisterRcx,WHvX64RegisterRdx,WHvX64RegisterRdi,
        WHvX64RegisterDr0,WHvX64RegisterDr6,WHvX64RegisterDr7,
        WHvX64RegisterRsp,WHvX64RegisterSs};
    WHV_REGISTER_VALUE regs[16]={0};
    regs[0].Segment.Selector=8;regs[0].Segment.Limit=0xffffffff;regs[0].Segment.Attributes=0xa09b;
    regs[1].Reg64=0x80000011;regs[3].Reg64=0x20;regs[4].Reg64=0x500;
    regs[5].Reg64=entry;regs[6].Reg64=2;
    for(unsigned i=7;i<=10;i++)regs[i].Reg64=UINT64_C(0xdeadbeefdeadbeef);
    regs[11].Reg64=stop;regs[12].Reg64=0xffff0ff0;regs[13].Reg64=callback?0x400:0x401;
    const uint64_t data=UINT64_C(0xffffffff8154e000),stack=UINT64_C(0xffffffff8154ff00);
    if(callback)regs[10].Reg64=data;
    regs[14].Reg64=stack;
    regs[15].Segment.Selector=16;regs[15].Segment.Limit=0xffffffff;regs[15].Segment.Attributes=0xc093;
    TRY(WHvSetVirtualProcessorRegisters(p,0,names,16,regs));
    WHV_RUN_VP_EXIT_CONTEXT out;
    TRY(WHvRunVirtualProcessor(p,0,&out,sizeof out));
    TRY(WHvGetVirtualProcessorRegisters(p,0,names,16,regs));
    printf("exit=%x rip=%llx vector=%u ecx=%llx edx:eax=%llx:%llx dr6=%llx\n",
        out.ExitReason,(unsigned long long)regs[5].Reg64,
        out.ExitReason==WHvRunVpExitReasonException?out.VpException.ExceptionType:255u,
        (unsigned long long)regs[8].Reg64,(unsigned long long)regs[9].Reg64,
        (unsigned long long)regs[7].Reg64,(unsigned long long)regs[12].Reg64);
    if(callback) {
        if(out.ExitReason!=WHvRunVpExitReasonException || out.VpException.ExceptionType!=13 ||
           !out.VpException.ExceptionInfo.ErrorCodeValid || out.VpException.ErrorCode ||
           out.VpException.ExceptionInfo.SoftwareException || regs[5].Reg64!=stop ||
           regs[8].Reg64!=0x1a0 || regs[10].Reg64!=data || regs[14].Reg64!=stack-24 ||
           memcmp(original,ram+0x4000,4096))goto done;
    } else if(out.ExitReason!=WHvRunVpExitReasonException || out.VpException.ExceptionType!=1 ||
       regs[5].Reg64!=stop || regs[7].Reg64 || regs[9].Reg64 || regs[8].Reg64!=0x8b ||
       regs[10].Reg64!=0x8b || !(regs[12].Reg64&1) || (regs[6].Reg64&0x100) ||
       memcmp(original,ram+0x4000,4096))goto done;
    status=0;
done:
    if(vp && FAILED(WHvDeleteVirtualProcessor(p,0)))status=1;
    if(p && FAILED(WHvDeletePartition(p)))status=1;
    VirtualFree(ram,0,MEM_RELEASE);return status;
}
