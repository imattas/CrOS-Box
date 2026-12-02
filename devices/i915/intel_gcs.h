#ifndef CROS_BOX_INTEL_GCS_H
#define CROS_BOX_INTEL_GCS_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
/* Intel 326776-003 10.1.43. Narrow SPI-boot GCS/POST transport model.
 * Explicit reset straps; only RPR writes implemented. Other changed controls
 * reject until their device/reset/security backends exist. Not a watchdog.
 * Unwritten POST shadows have no assumed reset value and reject reads. */
struct intel_gcs {
    uint32_t value;
    struct {bool valid;uint8_t value;} shadow[2][8];
};
static inline bool intel_gcs_init(struct intel_gcs *g,unsigned boot_strap,bool no_reboot){
    if(boot_strap!=3)return false; /* Other BIOS destinations lack backends. */
    memset(g,0,sizeof *g);g->value=(boot_strap<<10)|(no_reboot?0x20:0);return true;
}
static inline bool intel_gcs_access(struct intel_gcs *g,uint32_t offset,unsigned width,bool write,uint32_t *value){
    if(offset!=0x3410 || width!=4)return false;
    if(write){
        if((*value^g->value)&~UINT32_C(4))return false;
        g->value=*value;
    }else *value=g->value;
    return true;
}
static inline int intel_gcs_post_index(uint16_t port){
    if(port>=0x90 && port<=0x9f)port-=0x10;
    const uint16_t ports[]={0x80,0x84,0x85,0x86,0x88,0x8c,0x8d,0x8e};
    for(unsigned i=0;i<8;i++)if(port==ports[i])return (int)i;
    return -1;
}
/* Forwarding callback must reject without effects; success means the selected
 * bus sink accepted the byte. Shadows commit only after successful forwarding.
 * Alias bus address remains unchanged; alias shadow is the LPC register. */
static inline bool intel_gcs_post(struct intel_gcs *g,uint16_t port,unsigned width,bool write,uint32_t *value,
                                  bool (*forward)(void *,bool,uint16_t,uint8_t),void *ctx){
    int index=intel_gcs_post_index(port);
    if(index<0 || width!=1)return false;
    unsigned pci=(port<0x90 && (g->value&4))?1:0;
    if(write){
        if(!forward || !forward(ctx,pci,port,(uint8_t)*value))return false;
        g->shadow[pci][index].value=(uint8_t)*value;g->shadow[pci][index].valid=true;
    }else{
        if(!g->shadow[pci][index].valid)return false;
        *value=g->shadow[pci][index].value;
    }
    return true;
}
#endif
