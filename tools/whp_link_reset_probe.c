/* Original Link reset-entry probe. Documented scratchpads; no CPU impersonation.
 * Caller pins the original AP hash. Top 8 MiB ROM mapping only; no DRAM/low-ROM
 * alias/full chipset model. POST and scratchpad I/O are handled; other exits stop before
 * advancing RIP. Native WHP CPUID/MSR behavior is not an Ivy Bridge profile. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <intrin.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include "../include/link_boot_scratch.h"
#define CHECK(call) do{HRESULT hr=(call);if(FAILED(hr)){fprintf(stderr,"%s: %08lx\n",#call,(unsigned long)hr);goto done;}}while(0)
int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);if(argc!=2)return 2;
    struct link_boot_scratch scratch={0};
    int result=1;bool vp=false;WHV_PARTITION_HANDLE partition=NULL;
    uint8_t *rom=VirtualAlloc(NULL,0x800000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);if(!rom)return 1;
    FILE *file=fopen(argv[1],"rb");if(!file)goto done;
    size_t n=fread(rom,1,0x800000,file);int extra=fgetc(file);bool bad=ferror(file)!=0;fclose(file);
    if(n!=0x800000 || extra!=EOF || bad)goto done;
    CHECK(WHvCreatePartition(&partition));UINT32 count=1;
    CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    WHV_EXTENDED_VM_EXITS exits={0};exits.X64MsrExit=1;exits.ExceptionExit=1;
    WHV_X64_MSR_EXIT_BITMAP msrs={0};msrs.UnhandledMsrs=1;UINT64 exceptions=UINT64_C(1)<<13;
    CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
    CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeX64MsrExitBitmap,&msrs,sizeof msrs));
    CHECK(WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeExceptionExitBitmap,&exceptions,sizeof exceptions));
    CHECK(WHvSetupPartition(partition));
    CHECK(WHvMapGpaRange(partition,rom,UINT64_C(0xff800000),0x800000,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagExecute));
    CHECK(WHvCreateVirtualProcessor(partition,0,0));vp=true;
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterDs,WHvX64RegisterEs,WHvX64RegisterFs,
        WHvX64RegisterGs,WHvX64RegisterSs,WHvX64RegisterCr0,WHvX64RegisterCr3,WHvX64RegisterCr4,
        WHvX64RegisterEfer,WHvX64RegisterRip,WHvX64RegisterRflags,WHvX64RegisterRdx};
    WHV_REGISTER_VALUE v[13]={0};int cpu[4];__cpuid(cpu,1);
    for(unsigned i=0;i<6;i++){v[i].Segment.Limit=0xffff;v[i].Segment.Attributes=i?0x93:0x9b;}
    v[0].Segment.Base=0xffff0000;v[0].Segment.Selector=0xf000;v[6].Reg64=0x60000010;
    v[10].Reg64=0xfff0;v[11].Reg64=2;v[12].Reg64=(uint32_t)cpu[0];
    CHECK(WHvSetVirtualProcessorRegisters(partition,0,names,13,v));
    printf("Original Link reset-entry probe; native host signature=%08x; no Intel CPU/chipset profile\n",(unsigned)cpu[0]);
    for(unsigned step=0;step<64;step++){
        WHV_RUN_VP_EXIT_CONTEXT out={0};CHECK(WHvRunVirtualProcessor(partition,0,&out,sizeof out));
        printf("exit=%x CS=%04x base=%llx RIP=%llx\n",out.ExitReason,out.VpContext.Cs.Selector,
            (unsigned long long)out.VpContext.Cs.Base,(unsigned long long)out.VpContext.Rip);
        if(out.ExitReason==WHvRunVpExitReasonX64IoPortAccess){
            const WHV_X64_IO_PORT_ACCESS_CONTEXT *io=&out.IoPortAccess;
            printf("IO port=%04x write=%u width=%u RAX=%llx\n",io->PortNumber,io->AccessInfo.IsWrite,
                io->AccessInfo.AccessSize,(unsigned long long)io->Rax);
            if(io->PortNumber==0x80 && io->AccessInfo.IsWrite && io->AccessInfo.AccessSize==1 &&
               !io->AccessInfo.StringOp && !io->AccessInfo.RepPrefix && out.VpContext.InstructionLength){
                printf("POST=%02x\n",(unsigned)(io->Rax&255));
                WHV_REGISTER_NAME rip=WHvX64RegisterRip;WHV_REGISTER_VALUE next={0};
                next.Reg64=out.VpContext.Rip+out.VpContext.InstructionLength;
                CHECK(WHvSetVirtualProcessorRegisters(partition,0,&rip,1,&next));continue;
            }
            uint32_t value=(uint32_t)io->Rax;
            if(!io->AccessInfo.StringOp && !io->AccessInfo.RepPrefix &&
               out.VpContext.InstructionLength &&
               link_boot_scratch_io(&scratch,io->PortNumber,io->AccessInfo.AccessSize,
                                    io->AccessInfo.IsWrite!=0,&value)){
                printf("Scratchpad address=%08x host=%08x sata=%08x\n",
                       scratch.address,scratch.host,scratch.sata);
                WHV_REGISTER_NAME updated[]={WHvX64RegisterRip,WHvX64RegisterRax};
                WHV_REGISTER_VALUE values[2]={0};
                values[0].Reg64=out.VpContext.Rip+out.VpContext.InstructionLength;
                values[1].Reg64=value; /* IN EAX zero extends. OUT preserves RAX. */
                CHECK(WHvSetVirtualProcessorRegisters(partition,0,updated,
                      io->AccessInfo.IsWrite?1:2,values));continue;
            }
        }else if(out.ExitReason==WHvRunVpExitReasonMemoryAccess){
            printf("Memory GPA=%llx access=%u\n",(unsigned long long)out.MemoryAccess.Gpa,out.MemoryAccess.AccessInfo.AccessType);
        }else if(out.ExitReason==WHvRunVpExitReasonX64MsrAccess){
            printf("MSR=%08x write=%u EDX:EAX=%08x:%08x\n",out.MsrAccess.MsrNumber,out.MsrAccess.AccessInfo.IsWrite,
                (unsigned)out.MsrAccess.Rdx,(unsigned)out.MsrAccess.Rax);
        }else if(out.ExitReason==WHvRunVpExitReasonException){
            printf("Exception vector=%u error=%08x\n",out.VpException.ExceptionType,out.VpException.ErrorCode);
        }
        puts("Explicit stop; no response supplied or instruction skipped");result=3;break;
    }
done:
    if(vp && FAILED(WHvDeleteVirtualProcessor(partition,0)))result=1;
    if(partition && FAILED(WHvDeletePartition(partition)))result=1;
    VirtualFree(rom,0,MEM_RELEASE);return result;
}
