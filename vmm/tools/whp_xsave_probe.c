/* Backend configuration inventory, not a Link CPU profile or instruction test.
 * No CPUID overrides, guest binaries, disks or persistent VM state are used.
 * Microsoft: WHvCapabilityCodeProcessorXsaveFeatures and partition data types. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdbool.h>
#include <stdio.h>

static int probe(const char *label, const WHV_PROCESSOR_XSAVE_FEATURES *features) {
    printf("begin mode=%s requested=%016llx configured=%u\n",label,
        features?features->AsUINT64:0,(unsigned)(features!=NULL));
    WHV_PARTITION_HANDLE p=NULL;bool vp=false;int status=1;
    HRESULT hr=WHvCreatePartition(&p);
    const char *stage="create partition";
    if(FAILED(hr))goto done;
    UINT32 count=1;
    stage="processor count";
    hr=WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorCount,&count,sizeof count);
    if(FAILED(hr))goto done;
    if(features) {
        stage="set XSAVE features";
        hr=WHvSetPartitionProperty(p,WHvPartitionPropertyCodeProcessorXsaveFeatures,features,sizeof *features);
        if(FAILED(hr))goto done;
    }
    stage="setup partition";hr=WHvSetupPartition(p);if(FAILED(hr))goto done;
    stage="create VP";hr=WHvCreateVirtualProcessor(p,0,0);if(FAILED(hr))goto done;
    vp=true;
    for(unsigned state=0;state<2;state++) {
        if(state) {
            /* Explicit host setup, NOT evidence of guest XSETBV execution. */
            WHV_REGISTER_NAME names[]={WHvX64RegisterCr4,WHvX64RegisterXCr0};
            WHV_REGISTER_VALUE values[2]={0};values[0].Reg64=1ULL<<18;values[1].Reg64=7;
            stage="set CR4.OSXSAVE and XCR0";
            hr=WHvSetVirtualProcessorRegisters(p,0,names,2,values);if(FAILED(hr))goto done;
        }
        WHV_REGISTER_NAME names[]={WHvX64RegisterCr4,WHvX64RegisterXCr0};
        WHV_REGISTER_VALUE values[2]={0};
        stage="read registers";
        hr=WHvGetVirtualProcessorRegisters(p,0,names,2,values);if(FAILED(hr))goto done;
        printf("mode=%s state=%s cr4=%llx xcr0=%llx\n",label,
            state?"host-enabled":"initial",values[0].Reg64,values[1].Reg64);
        const UINT32 leaves[]={1,7,0xd,0xd,0xd,0xd,0xd,0xd};
        const UINT32 subs[]={0,0,0,1,2,5,6,7};
        for(unsigned i=0;i<sizeof leaves/sizeof leaves[0];i++) {
            WHV_CPUID_OUTPUT out;
            stage="query CPUID";
            hr=WHvGetVirtualProcessorCpuidOutput(p,0,leaves[i],subs[i],&out);if(FAILED(hr))goto done;
            printf("cpuid %08x:%08x = %08x %08x %08x %08x\n",
                leaves[i],subs[i],out.Eax,out.Ebx,out.Ecx,out.Edx);
        }
    }
    status=0;
done:
    if(FAILED(hr))fprintf(stderr,"mode=%s stage=%s HRESULT=%08lx\n",
        label,stage,(unsigned long)hr);
    if(vp && FAILED(WHvDeleteVirtualProcessor(p,0)))status=1;
    if(p && FAILED(WHvDeletePartition(p)))status=1;
    return status;
}
int main(void) {
    setvbuf(stdout,NULL,_IONBF,0);
    WHV_PROCESSOR_XSAVE_FEATURES available={0};UINT32 written=0;
    HRESULT hr=WHvGetCapability(WHvCapabilityCodeProcessorXsaveFeatures,&available,sizeof available,&written);
    if(FAILED(hr) || written!=sizeof available) {
        fprintf(stderr,"XSAVE capability failed: %08lx bytes=%u\n",(unsigned long)hr,written);return 1;
    }
    printf("capability=%016llx\n",available.AsUINT64);
    WHV_PROCESSOR_XSAVE_FEATURES legacy={0},avx2={0};
    legacy.XsaveSupport=1;legacy.XsaveoptSupport=1;legacy.AvxSupport=1;
    avx2=legacy;avx2.Avx2Support=1;avx2.FmaSupport=1;
    int baseline=probe("default",NULL);
    int full=probe("explicit-capability",&available);
    int restricted=probe("xsave-opt-avx",&legacy);
    int extended=probe("xsave-opt-avx-avx2-fma",&avx2);
    return baseline || full || restricted || extended;
}
