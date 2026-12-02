/* Read-only WHP capability observation. No VP, SMI injection or SMM execution.
 * An advertised APIC-SMI exit is not proof of an inbound SMI delivery API. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhvplatform.h>
#include <stdio.h>
int main(void){
    BOOL present=FALSE;WHV_EXTENDED_VM_EXITS exits={0};UINT32 written=0;
    HRESULT hr=WHvGetCapability(WHvCapabilityCodeHypervisorPresent,&present,sizeof present,&written);
    if(FAILED(hr) || written!=sizeof present){
        fprintf(stderr,"Hypervisor query failed: %08lx bytes=%lu\n",(unsigned long)hr,(unsigned long)written);return 1;
    }
    written=0;
    hr=WHvGetCapability(WHvCapabilityCodeExtendedVmExits,&exits,sizeof exits,&written);
    if(FAILED(hr) || written!=sizeof exits){
        fprintf(stderr,"Extended-exit query failed: %08lx bytes=%lu\n",(unsigned long)hr,(unsigned long)written);return 1;
    }
    printf("{\"hypervisor_present\":%s,\"extended_vm_exits\":\"0x%llx\","
           "\"apic_smi_exit_advertised\":%s,\"smi_injection_tested\":false,\"smm_execution_tested\":false}\n",
           present?"true":"false",(unsigned long long)exits.AsUINT64,
           exits.X64ApicSmiExitTrap?"true":"false");
    return 0;
}
