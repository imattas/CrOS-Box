#include "ivb_gtt_bus.h"
bool ivb_gtt_bus_reset_config(struct ivb_gtt_bus *b,struct ivb_gtt_window *g) {
    if(!b || !g)return false;
    b->window=g;b->command=0;
    return pci_memory_bar_init(&b->bar,0x400000,0,true,false);
}
bool ivb_gtt_bus_config(struct ivb_gtt_bus *b,unsigned o,unsigned n,bool w,uint32_t *v) {
    if(!b || !v)return false;
    if(o>=0x10 && o<0x18) {
        if(w)return pci_memory_bar_write(&b->bar,o-0x10,n,*v);
        return pci_memory_bar_read(&b->bar,o-0x10,n,v);
    }
    if((n!=1 && n!=2) || o<4 || o>=6 || o%n || n>6-o)return false;
    uint32_t mask=n==1?0xff:0xffff;unsigned shift=(o-4)*8;
    if(w) {
        if(*v&~mask)return false;
        b->command=(uint16_t)(((b->command&~(mask<<shift))|(*v<<shift))&0x407);
    }else *v=(b->command>>shift)&mask;
    return true;
}
bool ivb_gtt_bus_memory(struct ivb_gtt_bus *b,bool p,uint64_t a,unsigned n,bool w,uint32_t *v) {
    if(!b || !p || n!=4 || (b->bar.base>>39))return false;
    uint64_t offset;
    if(!pci_memory_bar_translate(&b->bar,(b->command&2)!=0,a,n,&offset))return false;
    return ivb_gtt_window_access(b->window,offset,n,w,v);
}
