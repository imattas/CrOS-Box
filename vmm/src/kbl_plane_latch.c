#include "kbl_plane_latch.h"
#include <string.h>
static bool overlap(const void *a,size_t n,const void *b,size_t k) {
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return x<=y?y-x<n:x-y<k;
}
static bool fields(const struct kbl_plane_snapshot *s) {
    return (!s->control || (s->control&~0x80100000u)==0x04002000) &&
        s->stride<=512 && !(s->size&~0x0fff1fffu) &&
        !(s->offset&~0x1fff1fffu) && !(s->surface&0x3ffff);
}
static bool valid(const struct kbl_plane_latch *p) {
    return p && fields(&p->programmed) && fields(&p->active) &&
        (!p->surface_pending || p->armed);
}
static void update(struct kbl_plane_latch *p,bool vblank) {
    if(vblank || !p->pipe_enabled) {
        p->active.offset=p->programmed.offset;
        p->active.surface=p->programmed.surface;
        if(p->armed) {
            p->active.control=p->programmed.control;
            p->active.stride=p->programmed.stride;
            p->active.size=p->programmed.size;
        }
        p->armed=false;p->surface_pending=false;
    } else if(!(p->active.control&0x80000000u)) {
        /* These fields have an additional plane-disabled update point.
         * CTL/SIZE/STRIDE still wait for an armed pipe update point. */
        p->active.offset=p->programmed.offset;
        p->active.surface=p->programmed.surface;
    }
}
void kbl_plane_latch_init(struct kbl_plane_latch *p,bool pipe) {
    if(p){memset(p,0,sizeof *p);p->pipe_enabled=pipe;}
}
bool kbl_plane_latch_write(struct kbl_plane_latch *p,uint64_t a,unsigned n,uint32_t v) {
    if(!valid(p) || n!=4 || p->surface_pending)return false;
    struct kbl_plane_latch next=*p;
    bool self_arm=!(p->active.control&0x80000000u);
    switch(a) {
    case 0x70180: next.programmed.control=v;next.armed|=self_arm;break;
    case 0x70188: next.programmed.stride=v;next.armed|=self_arm;break;
    case 0x70190: next.programmed.size=v;next.armed|=self_arm;break;
    case 0x701a4: next.programmed.offset=v;break;
    case 0x7019c: next.programmed.surface=v;next.armed=true;next.surface_pending=true;break;
    default:return false;
    }
    if(!valid(&next))return false;
    update(&next,false);*p=next;return true;
}
bool kbl_plane_latch_read(struct kbl_plane_latch *p,uint64_t a,unsigned n,uint32_t *v) {
    if(!valid(p) || !v || a!=0x701ac || n!=4 || overlap(v,sizeof *v,p,sizeof *p))return false;
    *v=p->active.surface;return true;
}
bool kbl_plane_latch_pipe(struct kbl_plane_latch *p,bool e) {
    if(!valid(p))return false;
    p->pipe_enabled=e;update(p,false);return true;
}
bool kbl_plane_latch_vblank(struct kbl_plane_latch *p) {
    if(!valid(p) || !p->pipe_enabled)return false;
    update(p,true);return true;
}
bool kbl_plane_latch_fetch(struct kbl_plane_latch *p,struct gen9_gtt_window *g,
                         struct guest_memory *m,unsigned row,void *out,size_t capacity,
                         gen9_gtt_allow allow,void *context) {
    if(!valid(p) || !p->pipe_enabled || !m || !m->data || !out || !capacity ||
       overlap(out,capacity,p,sizeof *p) || overlap(m->data,m->size,p,sizeof *p) ||
       !gen9_gtt_window_disjoint(g,p,sizeof *p))return false;
    return kbl_plane_fetch_line(&p->active,g,m,row,out,capacity,allow,context);
}
