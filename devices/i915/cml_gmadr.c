#include "cml_gmadr.h"
static uint64_t cml_aperture_size(uint8_t msac) {
    unsigned n=msac&31;
    if(n!=0 && n!=1 && n!=3 && n!=7 && n!=15 && n!=31)return 0;
    return (UINT64_C(128)<<20)*(n+1);
}
static bool cml_gmadr_overlaps(const void *a,size_t n,const void *b,size_t k) {
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return x<=y?y-x<n:x-y<k;
}
static bool cml_gmadr_valid(const struct cml_gmadr *b) {
    if(!b || !b->window)return false;
    uint64_t size=cml_aperture_size(b->msac);
    return size && b->bar.size==size && b->bar.wide && b->bar.prefetch &&
           !(b->bar.base&(size-1));
}
bool cml_gmadr_init(struct cml_gmadr *b,struct gen9_gtt_window *g,uint8_t msac) {
    uint64_t size=cml_aperture_size(msac);
    if(!b || !g || !size)return false;
    struct cml_gmadr next={0};next.window=g;next.msac=msac;
    if(!pci_memory_bar_init(&next.bar,size,0,true,true))return false;
    *b=next;return true;
}
bool cml_gmadr_config(struct cml_gmadr *b,unsigned o,unsigned n,bool w,uint32_t *v) {
    if(!cml_gmadr_valid(b) || !v || cml_gmadr_overlaps(v,sizeof *v,b,sizeof *b))return false;
    if(o==0x62 && n==1 && !w){*v=b->msac;return true;}
    if(o<0x18 || o>=0x20)return false;
    return w?pci_memory_bar_write(&b->bar,o-0x18,n,*v):
             pci_memory_bar_read(&b->bar,o-0x18,n,v);
}
bool cml_gmadr_transfer(struct cml_gmadr *b,bool enabled,bool ready,const struct gen9_fences *fences,
                       struct guest_memory *m,uint64_t a,void *p,size_t n,bool w,
                       gen9_gtt_allow allow,void *context) {
    if(!cml_gmadr_valid(b) || !ready || !fences || (b->bar.base>>39) || !m || !m->data ||
       !p || !n || n>4096 || !allow || cml_gmadr_overlaps(p,n,b,sizeof *b) ||
       cml_gmadr_overlaps(m->data,m->size,b,sizeof *b) || cml_gmadr_overlaps(p,n,fences,sizeof *fences) ||
       cml_gmadr_overlaps(m->data,m->size,fences,sizeof *fences))return false;
    uint64_t offset;
    if(!pci_memory_bar_translate(&b->bar,enabled,a,n,&offset))return false;
    if(gen9_fences_untiled(fences,offset,n))
        return gen9_gtt_window_transfer(b->window,m,offset,p,n,w,allow,context);
    uint64_t addresses[4096];
    for(size_t i=0;i<n;i++)if(!gen9_fences_translate(fences,offset+i,&addresses[i]))return false;
    return gen9_gtt_window_scatter(b->window,m,addresses,p,n,w,allow,context);
}
