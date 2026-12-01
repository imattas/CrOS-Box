#include "gen9_gtt_window.h"
#include <stdlib.h>
struct gen9_gtt_window {
    size_t count;
    uint64_t pte[1048576];
    uint8_t known[131072];
};
static bool overlaps(const void *a,size_t n,const void *b,size_t k) {
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return x<=y?y-x<n:x-y<k;
}
static bool known(const struct gen9_gtt_window *g,size_t i) {
    return (g->known[i/8]&(1u<<(i%8)))!=0;
}
struct gen9_gtt_window *gen9_gtt_window_create(size_t n) {
    if(n!=2097152 && n!=4194304 && n!=8388608)return NULL;
    struct gen9_gtt_window *g=calloc(1,sizeof *g);
    if(g)g->count=n/8;
    return g;
}
void gen9_gtt_window_destroy(struct gen9_gtt_window *g){free(g);}
bool gen9_gtt_window_disjoint(const struct gen9_gtt_window *g,const void *p,size_t n) {
    return g && p && n && !overlaps(p,n,g,sizeof *g);
}
bool gen9_gtt_window_access(struct gen9_gtt_window *g,uint64_t o,unsigned n,bool w,uint64_t *v) {
    if(!g || !v || n!=8 || o<0x800000 || o>=0x1000000 || (o&7) ||
       overlaps(v,sizeof *v,g,sizeof *g))return false;
    size_t i=(size_t)(o-0x800000)/8;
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
bool gen9_gtt_window_transfer(struct gen9_gtt_window *g,struct guest_memory *m,uint64_t a,
                             void *p,size_t n,bool w,gen9_gtt_allow f,void *c) {
    if(!g || !m || !p || !n || n>4096 ||
       overlaps(p,n,g,sizeof *g) || overlaps(m->data,m->size,g,sizeof *g))return false;
    uint64_t extent=(uint64_t)g->count*4096;
    if(a>=extent || n>extent-a)return false;
    size_t first=(size_t)(a>>12),last=(size_t)((a+n-1)>>12);
    if(!known(g,first) || !known(g,last))return false;
    return gen9_gtt_transfer(m,g->pte,g->count,a,p,n,w,f,c);
}
bool gen9_gtt_window_scatter(struct gen9_gtt_window *g,struct guest_memory *m,
                            const uint64_t *addresses,void *p,size_t n,bool w,
                            gen9_gtt_allow allow,void *context) {
    if(!g || !m || !m->data || !addresses || !p || !n || n>4096 || !allow)return false;
    if(overlaps(p,n,g,sizeof *g) || overlaps(m->data,m->size,g,sizeof *g) ||
       overlaps(p,n,m->data,m->size) || overlaps(addresses,n*8,m->data,m->size) ||
       overlaps(addresses,n*8,g,sizeof *g) || overlaps(addresses,n*8,p,n))return false;
    uint8_t *plan[4096];
    for(size_t i=0;i<n;i++) {
        uint64_t a=addresses[i],physical;
        if(a>=(uint64_t)g->count*4096 || !known(g,(size_t)(a>>12)) ||
           !gen9_gtt_decode(g->pte[a>>12],(unsigned)(a&4095),&physical))return false;
        plan[i]=guest_ptr(m,physical,1);
        if(!plan[i] || !allow(context,physical,1,w))return false;
    }
    uint8_t *host=p;
    for(size_t i=0;i<n;i++)if(w)*plan[i]=host[i];else host[i]=*plan[i];
    return true;
}
