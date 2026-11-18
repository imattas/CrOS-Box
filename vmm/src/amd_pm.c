#include "amd_pm.h"
#include <string.h>
/* coreboot e6103af7ae: amdblocks/acpi.h, acpi/acpi.h and Picasso Kconfig.
 * ACPI 6.4 section 4.8.3: PM1 control and WAK_STS semantics. */
#define PM1_STS UINT32_C(0xfed80800)
#define PM1_CNT UINT32_C(0xfed80804)
#define WAK_STS 0x8000u
#define SLP_EN 0x2000u
#define CONTROL_MASK 0x1c01u /* SLP_TYP and SCI_EN storage only. */
void amd_pm_cold_reset(struct amd_pm *p) { memset(p,0,sizeof *p); }
bool amd_pm_read(void *context,uint32_t address,void *bytes,size_t size) {
    struct amd_pm *p=context;uint32_t value;
    if(!bytes)return false;
    if(address==PM1_STS && size==2)value=p->status;
    else if(address==PM1_CNT && (size==2 || size==4))value=p->control;
    else return false;
    for(size_t i=0;i<size;i++)((uint8_t *)bytes)[i]=(uint8_t)(value>>(8*i));
    return true;
}
bool amd_pm_write(void *context,uint32_t address,const void *bytes,size_t size) {
    struct amd_pm *p=context;uint32_t value=0;
    if(!bytes || p->sleep_type)return false;
    if(!((address==PM1_STS && size==2) || (address==PM1_CNT && (size==2 || size==4))))return false;
    for(size_t i=0;i<size;i++)value|=(uint32_t)((const uint8_t *)bytes)[i]<<(8*i);
    if(address==PM1_STS) {
        if(value&~WAK_STS)return false; /* Other event sources not modeled. */
        p->status&=(uint16_t)~value;return true;
    }
    if(value&~(CONTROL_MASK|SLP_EN))return false;
    unsigned type=(value>>10)&7;
    if(type==2 || type>5)return false;
    if(value&SLP_EN) {
        if(!type || !p->sleep_request || !p->sleep_request(p->context,type))return false;
        p->sleep_type=type;
    }
    p->control=(uint16_t)(value&CONTROL_MASK);return true;
}
bool amd_pm_wake(struct amd_pm *p) {
    if(p->sleep_type!=1 && p->sleep_type!=3)return false;
    p->sleep_type=0;p->status|=WAK_STS;return true;
}
