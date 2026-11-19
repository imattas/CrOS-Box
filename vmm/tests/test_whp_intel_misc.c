/* Synthetic long-mode integration of explicit intel_misc state with WHP.
 * No Intel identity, firmware state, or original ChromeOS boot is claimed. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "intel_misc.h"
#include "intel_misc_decode.h"
#include "whp_fetch.h"
#define CHECK(c) do {HRESULT hr=(c);if(FAILED(hr)){fprintf(stderr,"%s: %08lx\n",#c,(unsigned long)hr);return 1;}}while(0)
struct fetch_context {WHV_PARTITION_HANDLE partition;const uint8_t *ram;};
static bool fetch_byte(void *context,uint64_t linear,uint8_t *byte) {
    struct fetch_context *c=context;
    return whp_fetch_instruction(c->partition,0,linear,c->ram,16384,byte,1)==WHP_FETCH_OK;
}
static int run(unsigned kind) {
    uint8_t *ram=VirtualAlloc(NULL,16384,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);assert(ram);
    const uint8_t program[]={
        0x31,0xc0,0x0f,0xa2,0x41,0x89,0xc0, /* CPUID(0); save EAX in R8D */
        0xb9,0xa0,1,0,0,0x0f,0x32,          /* ECX=1A0; RDMSR */
        0x25,0xff,0xff,0xbf,0xff,0x0f,0x30, /* clear bit22; WRMSR */
        0x31,0xc0,0x0f,0xa2,0x41,0x89,0xc1, /* CPUID(0); save EAX in R9D */
        0xb9,0xa0,1,0,0,0x0f,0x32,0x49,0x89,0xc2 /* RDMSR; save RAX in R10 */
    };
    assert(sizeof program==38);memcpy(ram,program,sizeof program);
    if(kind==0 || kind==4)ram[38]=0xf4;
    else if(kind==1) {const uint8_t tail[]={0x83,0xf0,1,0x0f,0x30,0xf4};memcpy(ram+38,tail,sizeof tail);}
    else if(kind==3) {const uint8_t tail[]={0x66,0x0f,0x32,0xf4};memcpy(ram+38,tail,sizeof tail);}
    else {const uint8_t tail[]={0xb9,0xef,0xbe,0xad,0xde,0x0f,0x32,0xf4};memcpy(ram+38,tail,sizeof tail);}
    ram[0x100]=0xf4;
    const uint64_t gdt[]={0,0x00af9b000000ffffULL,0x00cf93000000ffffULL};memcpy(ram+0x200,gdt,sizeof gdt);
    const uint64_t gate=0x00008e0000080100ULL;memcpy(ram+0x300+13*16,&gate,8);
    const uint64_t pages[]={0x2003,0x3003,0x83};
    for(unsigned i=0;i<3;i++)memcpy(ram+0x1000*(i+1),&pages[i],8);
    WHV_PARTITION_HANDLE p;CHECK(WHvCreatePartition(&p));
    UINT32 count=1;CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    WHV_EXTENDED_VM_EXITS exits={0};exits.ExceptionExit=1;exits.X64CpuidExit=1;
    UINT64 exceptions=1ULL<<13;UINT32 leaf=0;
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExceptionExitBitmap,&exceptions,sizeof exceptions));
    CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeCpuidExitList,&leaf,sizeof leaf));
    CHECK(WHvSetupPartition(p));
    CHECK(WHvMapGpaRange(p,ram,0,16384,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    CHECK(WHvCreateVirtualProcessor(p,0,0));
    WHV_CPUID_OUTPUT original;CHECK(WHvGetVirtualProcessorCpuidOutput(p,0,0,0,&original));
    /* Case 4 tests opaque preservation using a synthetic snapshot; it does
     * not import the Dell firmware's complete register/feature configuration. */
    const uint64_t base=1|(1ULL<<11)|(1ULL<<12)|(kind==4?INTEL_MISC_PRESERVE_BIT3:0);
    struct intel_misc state={0};
    if(kind==4)assert(intel_misc_init_preserved(&state,base|INTEL_MISC_CPUID_LIMIT,original.Eax,INTEL_MISC_PRESERVE_BIT3)==INTEL_MISC_OK);
    else assert(intel_misc_init(&state,base|INTEL_MISC_CPUID_LIMIT,original.Eax)==INTEL_MISC_OK);
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterSs,WHvX64RegisterDs,
        WHvX64RegisterGdtr,WHvX64RegisterIdtr,WHvX64RegisterCr0,WHvX64RegisterRip,
        WHvX64RegisterRsp,WHvX64RegisterRflags,WHvX64RegisterCr3,WHvX64RegisterCr4,WHvX64RegisterEfer};
    WHV_REGISTER_VALUE values[12]={0};
    values[0].Segment.Selector=8;values[0].Segment.Limit=0xffffffff;values[0].Segment.Attributes=0xa09b;
    values[1].Segment.Selector=16;values[1].Segment.Limit=0xffffffff;values[1].Segment.Attributes=0xc093;values[2]=values[1];
    values[3].Table.Base=0x200;values[3].Table.Limit=23;values[4].Table.Base=0x300;values[4].Table.Limit=14*16-1;
    values[5].Reg64=0x80000011;values[7].Reg64=0xf00;values[8].Reg64=2;
    values[9].Reg64=0x1000;values[10].Reg64=0x20;values[11].Reg64=0x500;
    CHECK(WHvSetVirtualProcessorRegisters(p,0,names,12,values));
    struct fetch_context fetch={p,ram};
    unsigned cpuid_count=0,reads=0,writes=0,reinjects=0;bool terminal=false,stopped=false;
    for(unsigned step=0;step<12;step++) {
        WHV_RUN_VP_EXIT_CONTEXT e;CHECK(WHvRunVirtualProcessor(p,0,&e,sizeof e));
        WHV_REGISTER_NAME regs[]={WHvX64RegisterRax,WHvX64RegisterRcx,WHvX64RegisterRdx,WHvX64RegisterRbx,WHvX64RegisterRip};
        WHV_REGISTER_VALUE v[5];CHECK(WHvGetVirtualProcessorRegisters(p,0,regs,5,v));
        uint64_t ip=e.VpContext.Rip;
        if(e.ExitReason==WHvRunVpExitReasonX64Cpuid) {
            assert((uint32_t)e.CpuidAccess.Rax==0 && (ip==2 || ip==23));
            uint32_t max=(uint32_t)e.CpuidAccess.DefaultResultRax;
            assert(intel_misc_leaf0(&state,&max)==INTEL_MISC_OK);
            v[0].Reg64=max;v[1].Reg64=(uint32_t)e.CpuidAccess.DefaultResultRcx;
            v[2].Reg64=(uint32_t)e.CpuidAccess.DefaultResultRdx;v[3].Reg64=(uint32_t)e.CpuidAccess.DefaultResultRbx;
            assert(v[1].Reg64==original.Ecx && v[2].Reg64==original.Edx && v[3].Reg64==original.Ebx);
            v[4].Reg64=ip+2;CHECK(WHvSetVirtualProcessorRegisters(p,0,regs,5,v));cpuid_count++;
        } else if(e.ExitReason==WHvRunVpExitReasonException) {
            struct intel_misc_fault fault={.profile_enabled=true,.long_mode=e.VpContext.Cs.Long,
                .error_valid=e.VpException.ExceptionInfo.ErrorCodeValid,.software=e.VpException.ExceptionInfo.SoftwareException,
                .vector=e.VpException.ExceptionType,.cpl=e.VpContext.Cs.Selector&3,
                .error_code=e.VpException.ErrorCode,.rip=ip,.rcx=v[1].Reg64};
            struct intel_misc_instruction instruction;
            enum intel_misc_decode_result decoded=intel_misc_decode(&fault,fetch_byte,&fetch,&instruction);
            if(decoded==INTEL_MISC_DECODE_UNRELATED) {
                assert(kind==2 && ip==43 && (uint32_t)v[1].Reg64==0xdeadbeef);
                assert(fault.vector==13 && fault.error_valid && fault.error_code==0 && !fault.software);
                WHV_REGISTER_NAME pending=WHvRegisterPendingEvent;WHV_REGISTER_VALUE event={0};
                event.ExceptionEvent.EventPending=1;event.ExceptionEvent.EventType=WHvX64PendingEventException;
                event.ExceptionEvent.DeliverErrorCode=fault.error_valid;event.ExceptionEvent.Vector=fault.vector;
                event.ExceptionEvent.ErrorCode=fault.error_code;
                event.ExceptionEvent.ExceptionParameter=e.VpException.ExceptionParameter;
                CHECK(WHvSetVirtualProcessorRegisters(p,0,&pending,1,&event));reinjects++;continue;
            }
            if(decoded==INTEL_MISC_DECODE_UNSUPPORTED) {
                assert(kind==3 && ip==38 && state.value==base);stopped=true;terminal=true;break;
            }
            assert(decoded==INTEL_MISC_DECODE_READ || decoded==INTEL_MISC_DECODE_WRITE);
            if(decoded==INTEL_MISC_DECODE_READ) {
                uint64_t value;assert(intel_misc_read(&state,&value)==INTEL_MISC_OK);
                v[0].Reg64=(uint32_t)value;v[2].Reg64=(uint32_t)(value>>32);reads++;
            } else {
                uint64_t value=(uint32_t)v[0].Reg64|((uint64_t)(uint32_t)v[2].Reg64<<32);
                enum intel_misc_result result=intel_misc_write(&state,value);
                if(result==INTEL_MISC_UNSUPPORTED) {
                    assert(kind==1 && ip==41 && state.value==base);stopped=true;terminal=true;break;
                }
                assert(result==INTEL_MISC_OK);writes++;
            }
            v[4].Reg64=instruction.next_rip;CHECK(WHvSetVirtualProcessorRegisters(p,0,regs,5,v));
        } else {
            assert(e.ExitReason==WHvRunVpExitReasonX64Halt);
            assert(ip==(kind==2?0x101u:39u));terminal=true;break;
        }
    }
    assert(terminal && cpuid_count==2 && reads==2 && writes==1 && state.value==base);
    assert(stopped==(kind==1 || kind==3) && reinjects==(kind==2));
    WHV_REGISTER_NAME observed[]={WHvX64RegisterR8,WHvX64RegisterR9,WHvX64RegisterR10,WHvX64RegisterRip};
    WHV_REGISTER_VALUE out[4];CHECK(WHvGetVirtualProcessorRegisters(p,0,observed,4,out));
    assert(out[0].Reg64==2 && out[1].Reg64==original.Eax && out[2].Reg64==base);
    if(kind==1)assert(out[3].Reg64==41);
    if(kind==3)assert(out[3].Reg64==38);
    if(kind==2) {uint64_t frame[6];memcpy(frame,ram+0xed0,sizeof frame);assert(frame[0]==0 && frame[1]==43 && frame[2]==8 && frame[4]==0xf00 && frame[5]==16);}
    printf("WHP misc case %u: CPUID %u -> %u, readback %llx, stopped=%u reinjected=%u\n",kind,(unsigned)out[0].Reg64,(unsigned)out[1].Reg64,(unsigned long long)out[2].Reg64,stopped,reinjects);
    CHECK(WHvDeleteVirtualProcessor(p,0));CHECK(WHvDeletePartition(p));VirtualFree(ram,0,MEM_RELEASE);return 0;
}
int main(void) {for(unsigned kind=0;kind<5;kind++)if(run(kind))return 1;return 0;}
