#include "amd_lapic.h"
#include <string.h>
void amd_lapic_init(struct amd_lapic *a,uint8_t id,bool bootstrap) {
    memset(a,0,sizeof *a);a->bar=UINT64_C(0xfee00000)|(bootstrap?0x100:0);a->id=id;a->svr=0xff;
}
bool amd_lapic_configure(struct amd_lapic *a,uint64_t value) {
    /* OSRR 56255 p77: base[47:12], enable[11], writable bootstrap-core[8]. */
    if(value&~(AMD_APIC_BASE_MASK|UINT64_C(0x900)))return false;
    a->bar=value;return true;
}
bool amd_lapic_contains(const struct amd_lapic *a,uint64_t address) {
    uint64_t base=a->bar&AMD_APIC_BASE_MASK;
    return (a->bar&0x800) && address>=base && address-base<4096;
}
bool amd_lapic_read(const struct amd_lapic *a,uint64_t address,void *bytes,size_t size) {
    if(!bytes || size!=4 || !amd_lapic_contains(a,address))return false;
    uint64_t offset=address-(a->bar&AMD_APIC_BASE_MASK);uint32_t value;
    switch(offset) {
    case 0x20:value=(uint32_t)a->id<<24;break;
    case 0x80:value=a->tpr;break;
    case 0xf0:value=a->svr;break;
    default:return false;
    }
    for(unsigned i=0;i<4;i++)((uint8_t *)bytes)[i]=(uint8_t)(value>>(i*8));
    return true;
}
bool amd_lapic_write(struct amd_lapic *a,uint64_t address,const void *bytes,size_t size) {
    if(!bytes || size!=4 || !amd_lapic_contains(a,address))return false;
    uint64_t offset=address-(a->bar&AMD_APIC_BASE_MASK);uint32_t value=0;
    for(unsigned i=0;i<4;i++)value|=(uint32_t)((const uint8_t *)bytes)[i]<<(i*8);
    if(value&~255u)return false;
    if(offset==0x80)a->tpr=(uint8_t)value;
    /* Software enable and focus/arbitration behavior are not implemented.
     * Reject those bits rather than acknowledging interrupt activation. */
    else if(offset==0xf0)a->svr=(uint8_t)value;
    else return false;
    return true;
}
bool amd_lapic_resume_ready(const struct amd_lapic *a) {
    return !(a->bar&0x800) && a->tpr==0 && a->svr==0xff;
}
