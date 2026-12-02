/* Synthetic diagnostic for WHP MMIO emulation after an instruction-fetch exit.
 * Supplied instruction bytes are copied verbatim from the fixture ROM. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <winhvemulation.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define CHECK(x) do { HRESULT h=(x); if(FAILED(h)){fprintf(stderr,"%s: %08lx\n",#x,(unsigned long)h);return 1;} }while(0)
struct state { WHV_PARTITION_HANDLE p; uint8_t *bytes; unsigned reads,writes,sets; };
static HRESULT CALLBACK io(void *c,WHV_EMULATOR_IO_ACCESS_INFO *a){(void)c;(void)a;return E_NOTIMPL;}
static HRESULT CALLBACK memory(void *c,WHV_EMULATOR_MEMORY_ACCESS_INFO *a){
    struct state *s=c;
    if(a->Direction){s->writes++;return E_NOTIMPL;}
    if(!a->AccessSize || a->AccessSize>8 || a->GpaAddress>0x3000-a->AccessSize)return E_INVALIDARG;
    s->reads++;memcpy(a->Data,s->bytes+a->GpaAddress,a->AccessSize);return S_OK;
}
static HRESULT CALLBACK get(void *c,const WHV_REGISTER_NAME *n,UINT32 count,WHV_REGISTER_VALUE *v){
    return WHvGetVirtualProcessorRegisters(((struct state*)c)->p,0,n,count,v);
}
static HRESULT CALLBACK set(void *c,const WHV_REGISTER_NAME *n,UINT32 count,const WHV_REGISTER_VALUE *v){
    struct state *s=c;s->sets++;return WHvSetVirtualProcessorRegisters(s->p,0,n,count,v);
}
static HRESULT CALLBACK translate(void *c,WHV_GUEST_VIRTUAL_ADDRESS a,WHV_TRANSLATE_GVA_FLAGS f,
                                 WHV_TRANSLATE_GVA_RESULT_CODE *code,WHV_GUEST_PHYSICAL_ADDRESS *g){
    WHV_TRANSLATE_GVA_RESULT result;
    HRESULT h=WHvTranslateGva(((struct state*)c)->p,0,a,f,&result,g);
    if(SUCCEEDED(h))*code=result.ResultCode;
    return h;
}
int main(void){
    setvbuf(stdout,NULL,_IONBF,0);
    struct state s={0};CHECK(WHvCreatePartition(&s.p));UINT32 count=1;
    CHECK(WHvSetPartitionProperty(s.p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    CHECK(WHvSetupPartition(s.p));CHECK(WHvCreateVirtualProcessor(s.p,0,0));
    s.bytes=VirtualAlloc(NULL,0x3000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);assert(s.bytes);
    WHV_EMULATOR_CALLBACKS callbacks={.Size=sizeof callbacks,.WHvEmulatorIoPortCallback=io,
        .WHvEmulatorMemoryCallback=memory,.WHvEmulatorGetVirtualProcessorRegisters=get,
        .WHvEmulatorSetVirtualProcessorRegisters=set,.WHvEmulatorTranslateGvaPage=translate};
    WHV_EMULATOR_HANDLE emulator;CHECK(WHvEmulatorCreateEmulator(&callbacks,&emulator));
    const struct {const char *name;uint8_t code[5];unsigned length;int mapped,supply;} cases[]={
        {"mapped-data-read",{0xa0,0,0x20},3,1,0},
        {"fetch-no-supplied-bytes",{0xa0,0,0x20},3,0,0},
        {"fetch-data-read",{0xa0,0,0x20},3,0,1},
        {"fetch-mov-immediate",{0xb8,0x34,0x12},3,0,1},
        {"fetch-nop",{0x90},1,0,1},
        {"fetch-jump",{0xeb,0x02},2,0,1},
        {"fetch-mov-cr3",{0x0f,0x22,0xd8},3,0,1}
    };
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++){
        memset(s.bytes,0,0x3000);memcpy(s.bytes+0x1000,cases[i].code,cases[i].length);s.bytes[0x2000]=0xa5;
        s.reads=s.writes=s.sets=0;
        CHECK(WHvMapGpaRange(s.p,s.bytes+0x1000,0x1000,0x1000,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagExecute));
        if(!cases[i].mapped)CHECK(WHvUnmapGpaRange(s.p,0x1000,0x1000));
        WHV_REGISTER_NAME n[]={WHvX64RegisterCs,WHvX64RegisterDs,WHvX64RegisterRip,WHvX64RegisterRflags,WHvX64RegisterRax,WHvX64RegisterCr0,WHvX64RegisterCr3};
        WHV_REGISTER_VALUE v[7]={0};v[0].Segment.Limit=v[1].Segment.Limit=0xffff;
        v[0].Segment.Attributes=0x9b;v[1].Segment.Attributes=0x93;v[2].Reg64=0x1000;v[3].Reg64=2;v[4].Reg64=i==6?0x2000:0x55;v[5].Reg64=0x10;
        CHECK(WHvSetVirtualProcessorRegisters(s.p,0,n,7,v));
        WHV_RUN_VP_EXIT_CONTEXT e={0};CHECK(WHvRunVirtualProcessor(s.p,0,&e,sizeof e));
        assert(e.ExitReason==WHvRunVpExitReasonMemoryAccess);
        assert(e.MemoryAccess.Gpa==(cases[i].mapped?0x2000u:0x1000u));
        assert(e.MemoryAccess.AccessInfo.AccessType==(cases[i].mapped?0u:2u));
        printf("case=%s exit_access=%u native_byte_count=%u\n",cases[i].name,e.MemoryAccess.AccessInfo.AccessType,e.MemoryAccess.InstructionByteCount);
        WHV_MEMORY_ACCESS_CONTEXT m=e.MemoryAccess;
        if(cases[i].supply){m.InstructionByteCount=(UINT8)cases[i].length;memcpy(m.InstructionBytes,s.bytes+0x1000,cases[i].length);}
        WHV_EMULATOR_STATUS status={0};HRESULT h=WHvEmulatorTryMmioEmulation(emulator,&s,&e.VpContext,&m,&status);
        CHECK(WHvGetVirtualProcessorRegisters(s.p,0,n,7,v));
        printf("hr=%08lx status=%08x success=%u reads=%u writes=%u sets=%u RIP=%llx RAX=%llx\n",
            (unsigned long)h,status.AsUINT32,status.EmulationSuccessful,s.reads,s.writes,s.sets,
            (unsigned long long)v[2].Reg64,(unsigned long long)v[4].Reg64);
        assert(!s.writes);
        if(i==0)assert(SUCCEEDED(h)&&status.EmulationSuccessful&&v[2].Reg64==0x1003&&(v[4].Reg64&255)==0xa5&&s.reads);
        if(SUCCEEDED(h)&&status.EmulationSuccessful){
            assert(v[2].Reg64==(i==5?0x1004u:0x1000u+cases[i].length));
            if(i<3)assert((v[4].Reg64&255)==0xa5);
            if(i==3)assert((v[4].Reg64&65535)==0x1234);
            if(i==4||i==5)assert(v[4].Reg64==0x55);
            if(i==6)assert(v[6].Reg64==0x2000);
        }
        if(!status.EmulationSuccessful){
            assert(v[2].Reg64==0x1000 && v[6].Reg64==0 && !s.sets);
        }
        printf("final CR3=%llx\n",(unsigned long long)v[6].Reg64);
        assert(!memcmp(s.bytes+0x1000,cases[i].code,cases[i].length)&&s.bytes[0x2000]==0xa5);
    }
    CHECK(WHvEmulatorDestroyEmulator(emulator));CHECK(WHvDeleteVirtualProcessor(s.p,0));CHECK(WHvDeletePartition(s.p));
    VirtualFree(s.bytes,0,MEM_RELEASE);puts("Emulation observations complete; not a general firmware CPU");return 0;
}
