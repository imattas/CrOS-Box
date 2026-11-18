#include "amd_mmconf.h"
#include <string.h>
#define BASE_MASK UINT64_C(0x0000fffffff00000)
void amd_mmconf_init(struct amd_mmconf *m) { memset(m,0,sizeof *m); }
bool amd_mmconf_configure(struct amd_mmconf *m,uint64_t value) {
    unsigned range=(unsigned)((value>>2)&15);
    if((value&~(BASE_MASK|UINT64_C(0x3d))) || range>8)return false;
    uint64_t size=UINT64_C(1)<<(20+range);
    if((value&1) && ((value&BASE_MASK)&(size-1)))return false;
    m->value=value;return true;
}
bool amd_mmconf_window(const struct amd_mmconf *m,uint64_t *base,uint64_t *size) {
    if(!(m->value&1))return false;
    *base=m->value&BASE_MASK;*size=UINT64_C(1)<<(20+((m->value>>2)&15));return true;
}
bool amd_mmconf_contains(const struct amd_mmconf *m,uint64_t address) {
    uint64_t base,size;
    return amd_mmconf_window(m,&base,&size) && address>=base && address-base<size;
}
static bool decode(const struct amd_mmconf *m,uint64_t address,size_t width,uint32_t *offset) {
    uint64_t base,size;
    if((width!=1 && width!=2 && width!=4) || (address&(width-1)) ||
       !amd_mmconf_window(m,&base,&size) || address<base || address-base>=size ||
       width>size-(address-base))return false;
    *offset=(uint32_t)(address-base);return true;
}
bool amd_mmconf_read(struct amd_mmconf *m,uint64_t address,void *bytes,size_t size) {
    uint32_t offset,value=0;
    if(!bytes || !m->read || !decode(m,address,size,&offset))return false;
    if(!m->read(m->context,offset>>20,(offset>>15)&31,(offset>>12)&7,offset&4095,(unsigned)size,&value))return false;
    for(size_t i=0;i<size;i++)((uint8_t *)bytes)[i]=(uint8_t)(value>>(i*8));
    return true;
}
bool amd_mmconf_write(struct amd_mmconf *m,uint64_t address,const void *bytes,size_t size) {
    uint32_t offset,value=0;
    if(!bytes || !m->write || !decode(m,address,size,&offset))return false;
    for(size_t i=0;i<size;i++)value|=(uint32_t)((const uint8_t *)bytes)[i]<<(i*8);
    return m->write(m->context,offset>>20,(offset>>15)&31,(offset>>12)&7,offset&4095,(unsigned)size,value);
}
