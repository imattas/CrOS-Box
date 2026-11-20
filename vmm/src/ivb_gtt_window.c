#include "ivb_gtt_window.h"
#include <stdlib.h>
/* Host-private representation of GSM. No guest CPU physical mapping. */
struct ivb_gtt_window {
    size_t count;
    uint32_t pte[524288];
    uint8_t known[65536];
};
static bool overlaps(const void *a,size_t n,const void *b,size_t k) {
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return x<=y?y-x<n:x-y<k;
}
static bool known(const struct ivb_gtt_window *g,size_t i) {
    return (g->known[i/8]&(1u<<(i%8)))!=0;
}
struct ivb_gtt_window *ivb_gtt_window_create(size_t n) {
    if(n!=1048576 && n!=2097152)return NULL;
    struct ivb_gtt_window *g=calloc(1,sizeof *g);
    if(g)g->count=n/4;
    return g;
}
void ivb_gtt_window_destroy(struct ivb_gtt_window *g){free(g);}
bool ivb_gtt_window_access(struct ivb_gtt_window *g,uint64_t o,unsigned n,bool w,uint32_t *v) {
    if(!g || !v || n!=4 || o<0x200000 || o>=0x400000 || (o&3) ||
       overlaps(v,sizeof *v,g,sizeof *g))return false;
    size_t i=(size_t)(o-0x200000)/4;
    if(i>=g->count)return false;
    if(w) {
        g->pte[i]=*v;
        g->known[i/8]|=(uint8_t)(1u<<(i%8));
    } else {
        if(!known(g,i))return false;
        *v=g->pte[i];
    }
    return true;
}
bool ivb_gtt_window_transfer(struct ivb_gtt_window *g,struct guest_memory *m,uint64_t a,
                           void *p,size_t n,bool w,ivb_gtt_allow f,void *c) {
    if(!g || !m || !p || !n || n>4096 ||
       overlaps(p,n,g,sizeof *g) || overlaps(m->data,m->size,g,sizeof *g))return false;
    uint64_t extent=(uint64_t)g->count*4096;
    if(a>=extent || n>extent-a)return false;
    size_t first=(size_t)(a>>12),last=(size_t)((a+n-1)>>12);
    if(!known(g,first) || !known(g,last))return false;
    return ivb_gtt_transfer(m,g->pte,g->count,a,p,n,w,f,c);
}
