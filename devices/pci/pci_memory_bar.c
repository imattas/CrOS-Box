#include "pci_memory_bar.h"
#include <string.h>

bool pci_memory_bar_init(struct pci_memory_bar *b,uint64_t size,uint64_t base,
                         bool wide,bool prefetch) {
    if(!b || size<16 || (size&(size-1)) || (base&(size-1)) ||
       (!wide && (size>=0x100000000ULL || base>UINT32_MAX)))return false;
    memset(b,0,sizeof *b);b->size=size;b->base=base;b->wide=wide;b->prefetch=prefetch;
    return true;
}
static bool valid(const struct pci_memory_bar *b,unsigned o,unsigned s) {
    return b && b->size && (s==1 || s==2 || s==4) && !(o&(s-1)) &&
           o<=(b->wide?8u:4u)-s;
}
static uint32_t mask(unsigned s) {return s==4?UINT32_MAX:(1u<<(s*8))-1;}
bool pci_memory_bar_read(const struct pci_memory_bar *b,unsigned o,unsigned s,uint32_t *out) {
    if(!out || !valid(b,o,s))return false;
    uint64_t v=b->base | (b->wide?4u:0u) | (b->prefetch?8u:0u);
    *out=(uint32_t)(v>>(o*8))&mask(s);return true;
}
bool pci_memory_bar_write(struct pci_memory_bar *b,unsigned o,unsigned s,uint32_t value) {
    if(!valid(b,o,s) || (value&~mask(s)))return false;
    uint64_t field=(uint64_t)mask(s)<<(o*8);
    uint64_t next=(b->base&~field)|((uint64_t)value<<(o*8));
    b->base=next&~(b->size-1)&(b->wide?UINT64_MAX:(uint64_t)UINT32_MAX);
    return true;
}
bool pci_memory_bar_translate(const struct pci_memory_bar *b,bool memory_enabled,
                              uint64_t address,uint64_t bytes,uint64_t *offset) {
    if(!b || !b->size || !memory_enabled || !offset || !bytes || address<b->base)
        return false;
    uint64_t delta=address-b->base;
    if(delta>=b->size || bytes>b->size-delta)return false;
    *offset=delta;return true;
}
