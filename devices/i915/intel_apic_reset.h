#ifndef CROS_BOX_INTEL_APIC_RESET_H
#define CROS_BOX_INTEL_APIC_RESET_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Intel SDM 253668-060US 10.4.4, 10.4.7.1 and 10.12.5.1.
 * Reset-state subset only: hardware enabled xAPIC, software disabled.
 * ID and BSP are explicit topology inputs. No writes, relocation, x2APIC
 * transitions, version, interrupts, timers, INIT or SIPI are implemented.
 * A caller must STOP on those operations, not discard them. */
struct intel_apic_reset {uint64_t base;uint8_t id;};
static inline void intel_apic_reset_init(struct intel_apic_reset *a,uint8_t id,bool bsp){
    *a=(struct intel_apic_reset){.base=UINT64_C(0xfee00800)|(bsp?0x100:0),.id=id};
}
static inline bool intel_apic_reset_msr(const struct intel_apic_reset *a,uint32_t index,uint64_t *value){
    if(!a||!value||index!=0x1b)return false;
    *value=a->base;return true;
}
static inline bool intel_apic_reset_read(const struct intel_apic_reset *a,uint64_t address,void *out,size_t size){
    if(!a||!out||size!=4)return false;
    uint32_t value;
    switch(address){
    case UINT64_C(0xfee00020):value=(uint32_t)a->id<<24;break;
    case UINT64_C(0xfee00080):value=0;break;
    case UINT64_C(0xfee000f0):value=0xff;break;
    default:return false;
    }
    for(unsigned i=0;i<4;i++)((uint8_t *)out)[i]=(uint8_t)(value>>(i*8));
    return true;
}
#endif
