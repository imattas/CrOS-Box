/* Test the WHP host register API, independently of guest MSR interception.
 * Fresh virtual processors only: no physical MSR writes, disks or guest image.
 * This is a capability observation, not a fabricated Intel CPU snapshot. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

static int probe(uint64_t requested) {
    WHV_PARTITION_HANDLE p=NULL;bool vp=false;int result=1;HRESULT hr;
#define TRY(call) do {hr=(call);if(FAILED(hr)){fprintf(stderr,"%s: %08lx\n",#call,(unsigned long)hr);goto done;}}while(0)
    TRY(WHvCreatePartition(&p));
    UINT32 count=1;
    TRY(WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count));
    TRY(WHvSetupPartition(p));
    TRY(WHvCreateVirtualProcessor(p,0,0));vp=true;
    /* Positive API control; a rejected candidate is not an API-wide failure. */
    WHV_REGISTER_NAME rip=WHvX64RegisterRip;
    WHV_REGISTER_VALUE control={0};control.Reg64=0x1234;
    TRY(WHvSetVirtualProcessorRegisters(p,0,&rip,1,&control));
    control.Reg64=0;
    TRY(WHvGetVirtualProcessorRegisters(p,0,&rip,1,&control));
    if(control.Reg64!=0x1234){fprintf(stderr,"RIP control mismatch\n");goto done;}

    WHV_REGISTER_NAME name=WHvX64RegisterMsrIa32MiscEnable;
    WHV_REGISTER_VALUE before={0},write={0},after={0};write.Reg64=requested;
    HRESULT get_before=WHvGetVirtualProcessorRegisters(p,0,&name,1,&before);
    HRESULT set=WHvSetVirtualProcessorRegisters(p,0,&name,1,&write);
    HRESULT get_after=WHvGetVirtualProcessorRegisters(p,0,&name,1,&after);
    printf("request=%016llx get-before=%08lx set=%08lx get-after=%08lx",
        (unsigned long long)requested,(unsigned long)get_before,(unsigned long)set,(unsigned long)get_after);
    /* Never report an output buffer as a register value after a failed call. */
    if(SUCCEEDED(get_before))printf(" before=%016llx",(unsigned long long)before.Reg64);
    if(SUCCEEDED(get_after))printf(" after=%016llx",(unsigned long long)after.Reg64);
    puts("");
    /* Zero is only for observed, exact state storage. A rejected candidate
     * stays a failed capability result, even when the control API works. */
    if(SUCCEEDED(get_before) && SUCCEEDED(set) && SUCCEEDED(get_after) && after.Reg64==requested)result=0;
done:
    if(vp && FAILED(WHvDeleteVirtualProcessor(p,0)))result=1;
    if(p && FAILED(WHvDeletePartition(p)))result=1;
    return result;
#undef TRY
}
int main(void) {
    setvbuf(stdout,NULL,_IONBF,0);
    int failed=probe(0);
    failed|=probe(UINT64_C(1)<<22);
    return failed;
}
