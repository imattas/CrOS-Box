#include "kbl_dpll_route.h"
#include <stddef.h>
static bool valid(const struct kbl_dpll_route *r) {
    return r && !(r->ctrl2 & ~UINT32_C(0xfffff));
}
static bool disjoint(const void *a,size_t an,const void *b,size_t bn) {
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return a && b && (x<=y ? y-x>=an : x-y>=bn);
}
bool kbl_dpll_route_reset(struct kbl_dpll_route *r,enum kbl_route_reset kind) {
    if(!r)return false;
    if(kind==KBL_ROUTE_GLOBAL) { r->ctrl2=0;return true; }
    return kind==KBL_ROUTE_DEVICE2_FLR && valid(r);
}
bool kbl_dpll_route_access(struct kbl_dpll_route *r,bool q,uint64_t a,unsigned n,bool w,uint32_t *v) {
    if(!valid(r) || !disjoint(r,sizeof *r,v,sizeof *v) || a!=0x6c05c || n!=4)return false;
    if(!w) { *v=r->ctrl2;return true; }
    if(*v & ~UINT32_C(0xfffff))return false;
    uint32_t changed=r->ctrl2 ^ *v;
    if(changed && !q)return false;
    for(unsigned p=0;p<5;p++) {
        /* Programming without manual override and returning to automatic
         * selection require an owner we do not yet model. Never discard writes. */
        if((changed & ((7u<<(3*p))|(1u<<(15+p)))) && !(*v & (1u<<(3*p))))return false;
    }
    r->ctrl2=*v;return true;
}
bool kbl_dpll_route_port(const struct kbl_dpll_route *r,unsigned p,unsigned *s,bool *g) {
    if(!valid(r) || p>=5 || !disjoint(r,sizeof *r,s,sizeof *s) ||
       !disjoint(r,sizeof *r,g,sizeof *g) || !disjoint(s,sizeof *s,g,sizeof *g) ||
       !(r->ctrl2 & (1u<<(3*p))))return false;
    *s=(r->ctrl2>>(3*p+1))&3;
    *g=!!(r->ctrl2 & (1u<<(15+p)));
    return true;
}
