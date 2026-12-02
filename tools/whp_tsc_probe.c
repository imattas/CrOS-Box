/* Standalone observation, not a HWCR model. No disk or original guest image.
 * Run under an external process timeout. QPC brackets each guest RDTSC;
 * interval bounds include VM entry/exit uncertainty instead of hiding it. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

int main(void){
    setvbuf(stdout,NULL,_IONBF,0);
    WHV_PARTITION_HANDLE p=NULL;bool vp=false;int rc=1;
    uint8_t *ram=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!ram)return 1;
    /* RDTSC; HLT. No intercept or replacement TSC is supplied. */
    const uint8_t code[]={0x0f,0x31,0xf4};memcpy(ram,code,sizeof code);
    HRESULT hr=S_OK;const char *stage="create";
#define TRY(s,c) do{stage=(s);hr=(c);if(FAILED(hr))goto done;}while(0)
    UINT64 capability=0,property=0;UINT32 size=0;
    TRY("clock capability",WHvGetCapability(WHvCapabilityCodeProcessorClockFrequency,
        &capability,sizeof capability,&size));
    if(size!=sizeof capability || !capability)goto done;
    TRY("create",WHvCreatePartition(&p));
    UINT32 count=1;
    TRY("count",WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    TRY("setup",WHvSetupPartition(p));
    size=0;
    TRY("clock property",WHvGetPartitionProperty(p,WHvPartitionPropertyCodeProcessorClockFrequency,
        &property,sizeof property,&size));
    if(size!=sizeof property || !property)goto done;
    printf("capability_hz=%llu partition_hz=%llu\n",
        (unsigned long long)capability,(unsigned long long)property);
    TRY("map",WHvMapGpaRange(p,ram,0,4096,WHvMapGpaRangeFlagRead|WHvMapGpaRangeFlagExecute));
    TRY("VP",WHvCreateVirtualProcessor(p,0,0));vp=true;
    WHV_REGISTER_NAME names[]={WHvX64RegisterCs,WHvX64RegisterSs,WHvX64RegisterCr0,
        WHvX64RegisterRip,WHvX64RegisterRflags,WHvX64RegisterRax,WHvX64RegisterRdx};
    WHV_REGISTER_VALUE regs[7]={0};
    regs[0].Segment.Selector=8;regs[0].Segment.Limit=0xffffffff;regs[0].Segment.Attributes=0xc09b;
    regs[1].Segment.Selector=16;regs[1].Segment.Limit=0xffffffff;regs[1].Segment.Attributes=0xc093;
    regs[2].Reg64=0x11;regs[4].Reg64=2;
    TRY("registers",WHvSetVirtualProcessorRegisters(p,0,names,7,regs));
    LARGE_INTEGER frequency,before[2],after[2];uint64_t tsc[2];
    if(!QueryPerformanceFrequency(&frequency) || frequency.QuadPart<=0)goto done;
    for(unsigned i=0;i<2;i++){
        if(i){
            Sleep(100);
            WHV_REGISTER_VALUE zero={0};WHV_REGISTER_NAME rip=WHvX64RegisterRip;
            TRY("rewind diagnostic",WHvSetVirtualProcessorRegisters(p,0,&rip,1,&zero));
        }
        WHV_RUN_VP_EXIT_CONTEXT out;
        if(!QueryPerformanceCounter(&before[i]))goto done;
        TRY("run",WHvRunVirtualProcessor(p,0,&out,sizeof out));
        if(!QueryPerformanceCounter(&after[i]))goto done;
        TRY("read registers",WHvGetVirtualProcessorRegisters(p,0,names,7,regs));
        printf("sample=%u exit=%x rip=%llu eax=%08x edx=%08x qpc_before=%lld qpc_after=%lld\n",
            i,out.ExitReason,(unsigned long long)regs[3].Reg64,(unsigned)regs[5].Reg64,
            (unsigned)regs[6].Reg64,before[i].QuadPart,after[i].QuadPart);
        if(out.ExitReason!=WHvRunVpExitReasonX64Halt || regs[3].Reg64!=sizeof code)goto done;
        tsc[i]=((uint64_t)(uint32_t)regs[6].Reg64<<32)|(uint32_t)regs[5].Reg64;
    }
    if(tsc[1]<=tsc[0] || before[1].QuadPart<=after[0].QuadPart)goto done;
    double ticks=(double)(tsc[1]-tsc[0])*(double)frequency.QuadPart;
    double low=ticks/(double)(after[1].QuadPart-before[0].QuadPart);
    double high=ticks/(double)(before[1].QuadPart-after[0].QuadPart);
    printf("qpc_hz=%lld tsc_delta=%llu observed_hz_min=%.0f observed_hz_max=%.0f property_in_bounds=%u\n",
        frequency.QuadPart,(unsigned long long)(tsc[1]-tsc[0]),low,high,
        (double)property>=low && (double)property<=high);
    /* A mismatch is reported, not interpreted as a calibrated hardware fact.
     * Successful classification only establishes valid reads and observations. */
    rc=0;
done:
    printf("stage=%s hr=%08lx observation_complete=%u\n",stage,(unsigned long)hr,rc==0);
    if(vp && FAILED(WHvDeleteVirtualProcessor(p,0)))rc=1;
    if(p && FAILED(WHvDeletePartition(p)))rc=1;
    VirtualFree(ram,0,MEM_RELEASE);return rc;
#undef TRY
}
