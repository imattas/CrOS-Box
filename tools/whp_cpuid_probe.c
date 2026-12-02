/* Read-only inventory of selected initial WHP virtual-CPU CPUID leaves.
 * No guest code is executed and no CPUID overrides are installed. This is not
 * a physical Link profile, exhaustive feature inventory or instruction test.
 * Microsoft: WHvGetVirtualProcessorCpuidOutput, not host __cpuid(). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

int main(void) {
    WHV_PARTITION_HANDLE partition=NULL;bool created=false;int status=1;
    HRESULT hr=WHvCreatePartition(&partition);
    if(FAILED(hr))goto done;
    UINT32 count=1;
    hr=WHvSetPartitionProperty(partition,WHvPartitionPropertyCodeProcessorCount,&count,sizeof(count));
    if(FAILED(hr))goto done;
    hr=WHvSetupPartition(partition);if(FAILED(hr))goto done;
    hr=WHvCreateVirtualProcessor(partition,0,0);if(FAILED(hr))goto done;
    created=true;
    const UINT32 leaves[]={0,1,7,0xd,0x40000000,0x80000000,0x80000001,
        0x80000002,0x80000003,0x80000004,0x80000007,0x80000008};
    printf("{\"scope\":\"selected initial WHP VP leaves, no overrides, subleaf zero\",\"leaves\":[\n");
    for(unsigned i=0;i<sizeof(leaves)/sizeof(leaves[0]);i++) {
        WHV_CPUID_OUTPUT output;
        hr=WHvGetVirtualProcessorCpuidOutput(partition,0,leaves[i],0,&output);
        if(FAILED(hr))goto done;
        printf("%s{\"leaf\":\"%08x\",\"eax\":\"%08x\",\"ebx\":\"%08x\",\"ecx\":\"%08x\",\"edx\":\"%08x\"}",
            i?",\n":"",leaves[i],output.Eax,output.Ebx,output.Ecx,output.Edx);
    }
    printf("\n]}\n");status=0;
done:
    if(FAILED(hr))fprintf(stderr,"CPUID probe failed: HRESULT 0x%08lx\n",(unsigned long)hr);
    if(created && FAILED(WHvDeleteVirtualProcessor(partition,0)))status=1;
    if(partition && FAILED(WHvDeletePartition(partition)))status=1;
    return status;
}
