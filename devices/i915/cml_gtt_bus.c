#include "cml_gtt_bus.h"
bool cml_gtt_bus_init(struct cml_gtt_bus *b,struct gen9_gtt_window *g) {
    if(!b || !g)return false;
    b->window=g;
    return pci_memory_bar_init(&b->bar,0x1000000,0,true,false);
}
bool cml_gtt_bus_config(struct cml_gtt_bus *b,unsigned o,unsigned n,bool w,uint32_t *v) {
    if(!b || !v || o<0x10 || o>=0x18)return false;
    if(w)return pci_memory_bar_write(&b->bar,o-0x10,n,*v);
    return pci_memory_bar_read(&b->bar,o-0x10,n,v);
}
bool cml_gtt_bus_memory(struct cml_gtt_bus *b,bool enabled,bool ready,
                        uint64_t a,unsigned n,bool w,uint64_t *v) {
    if(!b || !ready || n!=8 || (b->bar.base>>39))return false;
    uint64_t offset;
    if(!pci_memory_bar_translate(&b->bar,enabled,a,n,&offset))return false;
    return gen9_gtt_window_access(b->window,offset,n,w,v);
}
