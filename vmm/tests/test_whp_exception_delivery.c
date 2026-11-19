/* Compare native guest #GP delivery with intercepted/reinjected #GP delivery.
 * Isolated synthetic guest; no ChromeOS image or disk is used. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define CHECK(c) do { HRESULT hr=(c); if(FAILED(hr)) {fprintf(stderr,"%s: %08lx\n",#c,(unsigned long)hr);return 1;} } while(0)
static int run(unsigned selector_fault,unsigned intercept,uint32_t frame[4]) {
    uint8_t *ram=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);assert(ram);
    ram[0]=selector_fault?0x8e:0x0f;ram[1]=selector_fault?0xd8:0x32;
    ram[2]=0xf4;ram[0x100]=0xf4;
    const uint64_t gdt[]={0,0x00cf9b000000ffffULL,0x00cf93000000ffffULL};
    memcpy(ram+0x200,gdt,sizeof gdt);
    const uint64_t gate=0x00008e0000080100ULL;
    memcpy(ram+0x300+13*8,&gate,8);
    WHV_PARTITION_HANDLE p;CHECK(WHvCreatePartition(&p));
    UINT32 count=1;CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    if(intercept) {
        WHV_EXTENDED_VM_EXITS exits={0};exits.ExceptionExit=1;
        UINT64 mask=1ULL<<13;
        CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExtendedVmExits,&exits,sizeof exits));
        CHECK(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeExceptionExitBitmap,&mask,sizeof mask));
    }
    CHECK(WHvSetupPartition(p));
    CHECK(WHvMapGpaRange(p,ram,0,4096,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagWrite|WHvMapGpaRangeFlagExecute));
    CHECK(WHvCreateVirtualProcessor(p,0,0));
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterSs,WHvX64RegisterDs,
        WHvX64RegisterGdtr,WHvX64RegisterIdtr,WHvX64RegisterCr0,WHvX64RegisterRip,
        WHvX64RegisterRsp,WHvX64RegisterRflags,WHvX64RegisterRax,WHvX64RegisterRcx,WHvX64RegisterRdx};
    WHV_REGISTER_VALUE values[12]={0};
    values[0].Segment.Selector=8;values[0].Segment.Limit=0xffffffff;values[0].Segment.Attributes=0xc09b;
    values[1].Segment.Selector=16;values[1].Segment.Limit=0xffffffff;values[1].Segment.Attributes=0xc093;
    values[2]=values[1];values[3].Table.Base=0x200;values[3].Table.Limit=sizeof gdt-1;
    values[4].Table.Base=0x300;values[4].Table.Limit=14*8-1;
    values[5].Reg64=0x11;values[7].Reg64=0xf00;values[8].Reg64=2;
    values[9].Reg64=selector_fault?0x20:0x12345678;
    values[10].Reg64=0xdeadbeef;values[11].Reg64=0x87654321;
    CHECK(WHvSetVirtualProcessorRegisters(p,0,names,12,values));
    WHV_RUN_VP_EXIT_CONTEXT result;
    CHECK(WHvRunVirtualProcessor(p,0,&result,sizeof result));
    if(intercept) {
        assert(result.ExitReason==WHvRunVpExitReasonException);
        assert(result.VpContext.Rip==0 && result.VpException.ExceptionType==13);
        assert(result.VpException.ExceptionInfo.ErrorCodeValid);
        assert(!result.VpException.ExceptionInfo.SoftwareException);
        assert(result.VpException.ErrorCode==(selector_fault?0x20u:0u));
        WHV_REGISTER_VALUE event={0};event.ExceptionEvent.EventPending=1;
        event.ExceptionEvent.EventType=WHvX64PendingEventException;
        event.ExceptionEvent.DeliverErrorCode=1;event.ExceptionEvent.Vector=13;
        event.ExceptionEvent.ErrorCode=result.VpException.ErrorCode;
        WHV_REGISTER_NAME pending=WHvRegisterPendingEvent;
        CHECK(WHvSetVirtualProcessorRegisters(p,0,&pending,1,&event));
        CHECK(WHvRunVirtualProcessor(p,0,&result,sizeof result));
    }
    printf("selector=%u intercept=%u exit=%x rip=%llx\n",selector_fault,intercept,result.ExitReason,(unsigned long long)result.VpContext.Rip);
    assert(result.ExitReason==WHvRunVpExitReasonX64Halt && result.VpContext.Rip==0x101);
    WHV_REGISTER_VALUE after[12];CHECK(WHvGetVirtualProcessorRegisters(p,0,names,12,after));
    assert(after[7].Reg64==0xef0);
    for(unsigned i=9;i<12;i++)assert(after[i].Reg64==values[i].Reg64);
    memcpy(frame,ram+0xef0,16);
    assert(frame[0]==(selector_fault?0x20u:0u) && frame[1]==0 && frame[2]==8);
    printf("frame error=%x eip=%x cs=%x flags=%x\n",frame[0],frame[1],frame[2],frame[3]);
    CHECK(WHvDeleteVirtualProcessor(p,0));CHECK(WHvDeletePartition(p));VirtualFree(ram,0,MEM_RELEASE);return 0;
}
int main(void) {
    for(unsigned kind=0;kind<2;kind++) {
        uint32_t native[4],injected[4];
        if(run(kind,0,native)||run(kind,1,injected))return 1;
        assert(memcmp(native,injected,sizeof native)==0);
    }
    puts("WHP #GP reinjection matches native guest frames for MSR and selector faults");return 0;
}
