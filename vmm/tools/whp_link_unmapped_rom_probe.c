/* Original Link diagnostic using WHP instruction emulation with unmapped ROM.
 * ROM reads are bounded copies of the original image, not a cache model.
 * Native CPUID/MSR backend remains unchanged. Unsupported emulation stops.
 * Caller must verify AP hash and enforce an external timeout. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <winhvemulation.h>
#include <string.h>
#include <intrin.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include "link_boot_scratch.h"
#define CHECK(call) do{HRESULT hr=(call);if(FAILED(hr)){fprintf(stderr,"%s: %08lx\n",#call,(unsigned long)hr);goto done;}}while(0)

struct rom_state {WHV_PARTITION_HANDLE p;uint8_t *rom;unsigned reads;struct link_boot_scratch *scratch;};
static HRESULT CALLBACK rom_io(void *c,WHV_EMULATOR_IO_ACCESS_INFO *a){
 struct rom_state *s=c;
 printf("Emulated IO port=%04x write=%u width=%u value=%08x\n",a->Port,a->Direction,a->AccessSize,a->Data);
 if(a->Port==0x80 && a->Direction && a->AccessSize==1){printf("POST=%02x\n",a->Data&255);return S_OK;}
 uint32_t value=a->Data;
 if(!link_boot_scratch_io(s->scratch,a->Port,a->AccessSize,a->Direction!=0,&value))return E_NOTIMPL;
 if(!a->Direction)a->Data=value;
 return S_OK;
}
static HRESULT CALLBACK rom_read(void *c,WHV_EMULATOR_MEMORY_ACCESS_INFO *a){
 struct rom_state *s=c;
 if(a->Direction || !a->AccessSize || a->AccessSize>8 || a->GpaAddress<0xff800000ULL || a->GpaAddress>0x100000000ULL-a->AccessSize)return E_INVALIDARG;
 memcpy(a->Data,s->rom+(a->GpaAddress-0xff800000ULL),a->AccessSize);s->reads++;return S_OK;
}
static HRESULT CALLBACK rom_get(void *c,const WHV_REGISTER_NAME *n,UINT32 count,WHV_REGISTER_VALUE *v){return WHvGetVirtualProcessorRegisters(((struct rom_state*)c)->p,0,n,count,v);}
static HRESULT CALLBACK rom_set(void *c,const WHV_REGISTER_NAME *n,UINT32 count,const WHV_REGISTER_VALUE *v){return WHvSetVirtualProcessorRegisters(((struct rom_state*)c)->p,0,n,count,v);}
static HRESULT CALLBACK rom_translate(void *c,WHV_GUEST_VIRTUAL_ADDRESS a,WHV_TRANSLATE_GVA_FLAGS f,WHV_TRANSLATE_GVA_RESULT_CODE *code,WHV_GUEST_PHYSICAL_ADDRESS *g){
 WHV_TRANSLATE_GVA_RESULT r;HRESULT h=WHvTranslateGva(((struct rom_state*)c)->p,0,a,f,&r,g);if(SUCCEEDED(h))*code=r.ResultCode;return h;
}
int main(int argc,char **argv){
    setvbuf(stdout,NULL,_IONBF,0);if(argc!=2)return 2;
    struct link_boot_scratch scratch={0};
    WHV_EMULATOR_HANDLE emulator=NULL;struct rom_state rs={0};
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
    rs.p=partition;rs.rom=rom;rs.scratch=&scratch;
    WHV_EMULATOR_CALLBACKS cb={.Size=sizeof cb,.WHvEmulatorIoPortCallback=rom_io,.WHvEmulatorMemoryCallback=rom_read,.WHvEmulatorGetVirtualProcessorRegisters=rom_get,.WHvEmulatorSetVirtualProcessorRegisters=rom_set,.WHvEmulatorTranslateGvaPage=rom_translate};
    CHECK(WHvEmulatorCreateEmulator(&cb,&emulator));
    CHECK(WHvCreateVirtualProcessor(partition,0,0));vp=true;
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterDs,WHvX64RegisterEs,WHvX64RegisterFs,
        WHvX64RegisterGs,WHvX64RegisterSs,WHvX64RegisterCr0,WHvX64RegisterCr3,WHvX64RegisterCr4,
        WHvX64RegisterEfer,WHvX64RegisterRip,WHvX64RegisterRflags,WHvX64RegisterRdx};
    WHV_REGISTER_VALUE v[13]={0};int cpu[4];__cpuid(cpu,1);
    for(unsigned i=0;i<6;i++){v[i].Segment.Limit=0xffff;v[i].Segment.Attributes=i?0x93:0x9b;}
    v[0].Segment.Base=0xffff0000;v[0].Segment.Selector=0xf000;v[6].Reg64=0x60000010;
    v[10].Reg64=0xfff0;v[11].Reg64=2;v[12].Reg64=(uint32_t)cpu[0];
    CHECK(WHvSetVirtualProcessorRegisters(partition,0,names,13,v));
    printf("Original Link unmapped-ROM diagnostic; native host signature=%08x; no Intel CPU/chipset profile\n",(unsigned)cpu[0]);
    for(unsigned step=0;step<256;step++){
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
            WHV_EMULATOR_STATUS st={0};HRESULT eh=WHvEmulatorTryMmioEmulation(emulator,&rs,&out.VpContext,&out.MemoryAccess,&st);
            printf("ROM emulator hr=%08lx status=%08x reads=%u\n",(unsigned long)eh,st.AsUINT32,rs.reads);
            if(SUCCEEDED(eh)&&st.EmulationSuccessful)continue;
        }else if(out.ExitReason==WHvRunVpExitReasonX64MsrAccess){
            printf("MSR=%08x write=%u EDX:EAX=%08x:%08x\n",out.MsrAccess.MsrNumber,out.MsrAccess.AccessInfo.IsWrite,
                (unsigned)out.MsrAccess.Rdx,(unsigned)out.MsrAccess.Rax);
        }else if(out.ExitReason==WHvRunVpExitReasonException){
            printf("Exception vector=%u error=%08x\n",out.VpException.ExceptionType,out.VpException.ErrorCode);
        }
        WHV_REGISTER_NAME stopped_names[]={WHvX64RegisterRip,WHvX64RegisterCr3};
        WHV_REGISTER_VALUE stopped[2]={0};
        CHECK(WHvGetVirtualProcessorRegisters(partition,0,stopped_names,2,stopped));
        printf("Stopped RIP=%llx CR3=%llx; no retry or instruction skip\n",(unsigned long long)stopped[0].Reg64,(unsigned long long)stopped[1].Reg64);
        result=3;break;
    }
done:
    if(emulator && FAILED(WHvEmulatorDestroyEmulator(emulator)))result=1;
    if(vp && FAILED(WHvDeleteVirtualProcessor(partition,0)))result=1;
    if(partition && FAILED(WHvDeletePartition(partition)))result=1;
    VirtualFree(rom,0,MEM_RELEASE);return result;
}
