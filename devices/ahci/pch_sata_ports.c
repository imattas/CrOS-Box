#include "pch_sata_ports.h"

bool pch_sata_ports_init(struct pch_sata_ports *p,uint8_t allowed) {
    if(!p || p->initialized || (allowed&~0x3f))return false;
    *p=(struct pch_sata_ports){.allowed=allowed,.initialized=true};return true;
}
bool pch_sata_ports_bind_retry(struct pch_sata_ports *p){
    if(!p || !p->initialized || p->retry_supported)return false;
    p->retry_supported=true;return true;
}
bool pch_sata_ports_read(const struct pch_sata_ports *p,uint16_t *value) {
    if(!p || !p->initialized || !value)return false;
    *value=(uint16_t)(p->enabled|((uint16_t)p->present<<8)|(p->retry_enabled?0x8000:0));return true;
}
enum pch_sata_ports_result pch_sata_ports_write(struct pch_sata_ports *p,uint16_t value) {
    if(!p || !p->initialized)return PCH_SATA_PORTS_REJECTED;
    if((value&0x8000) && !p->retry_supported)return PCH_SATA_PORTS_UNSUPPORTED;
    uint8_t enabled=(uint8_t)value&p->allowed;
    uint8_t changed=enabled^p->enabled;
    for(unsigned i=0;i<6;i++)
        if((changed&(1u<<i)) && p->generation[i]==UINT64_MAX)return PCH_SATA_PORTS_REJECTED;
    for(unsigned i=0;i<6;i++)if(changed&(1u<<i))++p->generation[i];
    p->retry_enabled=(value&0x8000)!=0;
    p->enabled=enabled;p->present&=enabled;p->observed&=enabled;
    return PCH_SATA_PORTS_OK;
}
bool pch_sata_ports_enabled(const struct pch_sata_ports *p,unsigned port,uint64_t generation) {
    return p && p->initialized && port<6 && (p->enabled&(1u<<port)) && p->generation[port]==generation;
}
bool pch_sata_ports_observe(struct pch_sata_ports *p,unsigned port,uint64_t generation,bool present) {
    if(!pch_sata_ports_enabled(p,port,generation))return false;
    uint8_t bit=(uint8_t)(1u<<port);
    if(present) { p->present|=bit;p->observed|=bit; }
    else p->observed&=(uint8_t)~bit;
    return true;
}
bool pch_sata_ports_power_reset(struct pch_sata_ports *p) {
    if(!p || !p->initialized)return false;
    for(unsigned i=0;i<6;i++)if(p->generation[i]==UINT64_MAX)return false;
    for(unsigned i=0;i<6;i++)++p->generation[i];
    p->enabled=p->present=p->observed=0;p->retry_enabled=false;return true;
}
