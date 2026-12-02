#include "ahci_interrupt.h"

#define PXIE_MANDATORY UINT32_C(0x7dc0007f)
#define PXIE_VALID UINT32_C(0xfdc000ff)
#define PXIS_W1C UINT32_C(0xfd8000af)

static bool valid_port(const struct ahci_interrupt *h,unsigned port) {
    return h && h->initialized && port<32 && (h->implemented&(UINT32_C(1)<<port));
}
bool ahci_interrupt_init(struct ahci_interrupt *h,uint32_t implemented,
    uint32_t *const sources[32],const uint32_t masks[32]) {
    if(!h || h->initialized || !implemented || !sources || !masks)return false;
    for(unsigned i=0;i<32;i++) {
        if(!(implemented&(UINT32_C(1)<<i))) {
            if(sources[i] || masks[i])return false;
            continue;
        }
        if(!sources[i] || (masks[i]&~PXIE_VALID) ||
           (masks[i]&PXIE_MANDATORY)!=PXIE_MANDATORY)return false;
        for(unsigned j=0;j<i;j++)if(sources[i]==sources[j])return false;
    }
    *h=(struct ahci_interrupt){.implemented=implemented,.initialized=true};
    for(unsigned i=0;i<32;i++) {
        h->ports[i].status=sources[i];h->ports[i].enable_mask=masks[i];
    }
    return true;
}
static void set_status(struct ahci_interrupt *h,uint32_t value,enum ahci_interrupt_change reason){
    uint32_t before=h->status;h->status=value;
    if(before!=value && h->observer)h->observer(h->observer_context,before,value,reason);
}
bool ahci_interrupt_observe(struct ahci_interrupt *h,ahci_interrupt_observer observer,void *context){
    if(!h || !h->initialized || h->observer || !observer || h->status)return false;
    for(unsigned i=0;i<32;i++)if(h->ports[i].enable)return false;
    h->observer=observer;h->observer_context=context;return true;
}
void ahci_interrupt_reset_global(struct ahci_interrupt *h){
    if(h && h->initialized)set_status(h,0,AHCI_INTERRUPT_RESET);
}
void ahci_interrupt_sync(struct ahci_interrupt *h) {
    if(!h || !h->initialized)return;
    uint32_t status=h->status;
    for(unsigned i=0;i<32;i++)if(valid_port(h,i) &&
        (*h->ports[i].status&h->ports[i].enable))status|=UINT32_C(1)<<i;
    set_status(h,status,AHCI_INTERRUPT_SYNC);
}
bool ahci_interrupt_enable(struct ahci_interrupt *h,unsigned port,uint32_t value) {
    if(!valid_port(h,port))return false;
    ahci_interrupt_sync(h);
    h->ports[port].enable=value&h->ports[port].enable_mask;
    ahci_interrupt_sync(h);return true;
}
bool ahci_interrupt_ack_port(struct ahci_interrupt *h,unsigned port,uint32_t value) {
    if(!valid_port(h,port))return false;
    ahci_interrupt_sync(h);
    *h->ports[port].status&=~(value&PXIS_W1C&h->ports[port].enable_mask);
    ahci_interrupt_sync(h);return true;
}
void ahci_interrupt_ack_global(struct ahci_interrupt *h,uint32_t value) {
    if(!h || !h->initialized)return;
    ahci_interrupt_sync(h);
    set_status(h,h->status&~(value&h->implemented),AHCI_INTERRUPT_ACK);
    ahci_interrupt_sync(h);
}
bool ahci_interrupt_line(const struct ahci_interrupt *h,bool ghc_ie,bool pci_disabled) {
    return h && h->initialized && h->status && ghc_ie && !pci_disabled;
}
