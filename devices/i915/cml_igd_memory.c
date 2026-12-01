#include "cml_igd_memory.h"
static bool cml_memory_valid(const struct cml_igd_memory *m) {
    if(!m || (m->ggc&0x38) || !m->tolud || !m->bdsm || !m->bgsm ||
       ((m->tolud|m->bdsm|m->bgsm)&0xfffff) || m->tolud>m->ram_bytes)return false;
    unsigned d=m->ggc>>8,g=(m->ggc>>6)&3;
    if((d!=1 && d!=2) || !g)return false;
    uint64_t dsm=(uint64_t)d*32*1048576,gsm=(UINT64_C(1)<<g)*1048576;
    return dsm<=m->tolud && m->bdsm==m->tolud-dsm &&
           gsm<=m->bdsm && m->bgsm==m->bdsm-gsm;
}
bool cml_igd_memory_configure(struct cml_igd_memory *m,uint16_t ggc,
                             uint32_t top,uint32_t data,uint32_t table,uint64_t ram) {
    struct cml_igd_memory next={ggc,top,data,table,ram};
    if(!m || !cml_memory_valid(&next))return false;
    *m=next;return true;
}
bool cml_igd_memory_read(const struct cml_igd_memory *m,bool gpu,
                        unsigned o,unsigned n,uint32_t *v) {
    if(!v || !cml_memory_valid(m) || (n!=1 && n!=2 && n!=4) || (o&(n-1)))return false;
    unsigned base,size;uint32_t value;
    if(o>=0x50 && o<0x52){base=0x50;size=2;value=m->ggc;}
    else if(gpu && o>=0x5c && o<0x60){base=0x5c;size=4;value=m->bdsm;}
    else if(!gpu && o>=0xb0 && o<0xb4){base=0xb0;size=4;value=m->bdsm;}
    else if(!gpu && o>=0xb4 && o<0xb8){base=0xb4;size=4;value=m->bgsm;}
    else if(!gpu && o>=0xbc && o<0xc0){base=0xbc;size=4;value=m->tolud;}
    else return false;
    if(n>size-(o-base))return false;
    *v=(value>>((o-base)*8))&(n==4?UINT32_MAX:(1u<<(n*8))-1);
    return true;
}
