#ifndef CROS_BOX_INTEL_RTC_RAM_H
#define CROS_BOX_INTEL_RTC_RAM_H
#include <stdbool.h>
#include <stdint.h>
/* Intel 326776-003 sections 10.1.41, 13.6.1, 5.11.3.
 * SRAM/address/protection subset, not an RTC clock or interrupt generator.
 * Zero-initialize bookkeeping before first reset. Unknown SRAM remains invalid
 * until written; zero initialization does NOT assert a hardware RAM reset value.
 * A caller may supply persistent RAM and validity separately from core reset. */
struct intel_rtc_ram {
    uint8_t ram[256];bool valid[256];
    uint8_t control,index[2],nmi_mask;bool upper_index_valid;
};
static inline void intel_rtc_ram_system_reset(struct intel_rtc_ram *r){
    r->control=0;r->index[0]=0;r->index[1]=0;
    r->nmi_mask=0x80;r->upper_index_valid=false;
    /* System/core reset does not erase battery-backed SRAM. Not RTCRST. */
}
static inline bool intel_rtc_ram_config(struct intel_rtc_ram *r,uint32_t offset,
                                       unsigned width,bool write,uint32_t *value){
    if(offset!=0x3400 || width!=4)return false;
    if(!write){*value=r->control;return true;}
    if(*value&~UINT32_C(0x1c))return false;
    r->control=(uint8_t)(*value|(r->control&0x18));return true;
}
static inline bool intel_rtc_ram_io(struct intel_rtc_ram *r,uint16_t port,
                                   unsigned width,bool write,uint32_t *value){
    if(port<0x70 || port>0x77 || width!=1)return false;
    unsigned bank=(port&2) && (r->control&4)?1:0;
    if(!(port&1)){
        /* Port70 normal reads unsupported; port74 bit7 has conflicting text.
         * Extended-index readback and Alt Access mode are not implemented. */
        if(!write)return false;
        uint8_t byte=(uint8_t)*value;
        if(bank && (byte&0x80))return false;
        r->index[bank]=byte&0x7f;
        if(bank)r->upper_index_valid=true;else r->nmi_mask=byte&0x80;
        return true;
    }
    if(bank && !r->upper_index_valid)return false;
    unsigned index=r->index[bank],address=bank*128+index;
    if(!bank && index<14)return false; /* separate time/control model required */
    if(index>=0x38 && index<=0x3f && (r->control&(bank?0x10:8))){
        /* Writes are dropped. Reads have unspecified data: explicit stop,
         * no leakage of protected bytes or invented hardware return value. */
        return write;
    }
    if(write){r->ram[address]=(uint8_t)*value;r->valid[address]=true;return true;}
    if(!r->valid[address])return false;
    *value=r->ram[address];return true;
}
#endif
