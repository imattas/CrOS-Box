#include "kbl_display_domain.h"
#include <stdlib.h>
#include <string.h>
enum clock_mode { MANUAL_EVENTS, CLOCKED_EVENTS, UNSYNCHRONIZED };
struct kbl_display_domain {
    struct kbl_power_well power;
    struct kbl_plane_latch plane;
    bool known;
    struct kbl_vblank_timeline clock;
    enum clock_mode clock_mode;
    bool vblank_pending;
};
static bool overlap(const void *a,size_t an,const void *b,size_t bn) {
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return x<=y?y-x<an:x-y<bn;
}
static bool state(struct kbl_display_domain *d,bool *on) {
    uint32_t v=0;
    if(!d || !kbl_power_well_access(&d->power,0x45400,4,false,&v))return false;
    *on=!!(v&(1u<<28));return true;
}
static bool requested(const struct kbl_power_well *p) {
    return !!((p->request[0]|p->request[1]|p->external)&(1u<<KBL_PW1));
}
static bool quiet(const struct kbl_display_domain *d) {
    return d->known && (!d->plane.pipe_enabled && !(d->plane.active.control&0x80000000u) &&
                        !d->plane.surface_pending && !d->plane.armed);
}
static bool ready(struct kbl_display_domain *d) {
    bool on;
    return state(d,&on) && on && d->known && requested(&d->power);
}
static bool allowed_power(struct kbl_display_domain *d,const struct kbl_power_well *next) {
    return requested(next) || !(next->state&(1u<<KBL_PW1)) || quiet(d);
}
struct kbl_display_domain *kbl_display_domain_create(void) {
    struct kbl_display_domain *d=calloc(1,sizeof *d);
    if(d) { kbl_power_well_init(&d->power);kbl_plane_latch_init(&d->plane,false); }
    return d;
}
void kbl_display_domain_destroy(struct kbl_display_domain *d) { free(d); }
bool kbl_display_domain_fuses(struct kbl_display_domain *d,bool a,bool b) {
    return d && kbl_power_well_fuses(&d->power,a,b);
}
bool kbl_display_domain_external(struct kbl_display_domain *d,uint8_t v) {
    if(!d)return false;
    struct kbl_power_well next=d->power;
    if(!kbl_power_well_external(&next,v) || !allowed_power(d,&next))return false;
    d->power=next;return true;
}
bool kbl_display_domain_complete(struct kbl_display_domain *d,unsigned w,bool e) {
    if(!d || (w==KBL_PW1 && !e && !quiet(d)))return false;
    if(!kbl_power_well_complete(&d->power,w,e))return false;
    if(w==KBL_PW1 && !e) { d->known=false;d->clock_mode=UNSYNCHRONIZED; }
    return true;
}
bool kbl_display_domain_bind(struct kbl_display_domain *d,const struct kbl_plane_latch *p) {
    bool on;
    if(!state(d,&on) || !on || !requested(&d->power) || d->known || !p ||
       overlap(p,sizeof *p,d,sizeof *d))return false;
    struct kbl_plane_latch copy=*p;uint32_t live;
    if(!kbl_plane_latch_read(&copy,0x701ac,4,&live))return false;
    d->plane=copy;d->known=true;d->clock_mode=MANUAL_EVENTS;return true;
}
bool kbl_display_domain_access(struct kbl_display_domain *d,uint64_t a,unsigned n,bool w,uint32_t *v) {
    bool on;
    if(!state(d,&on) || !v || n!=4 || overlap(v,sizeof *v,d,sizeof *d))return false;
    if(a==0x45400 || a==0x45404) {
        struct kbl_power_well next=d->power;
        if(!kbl_power_well_access(&next,a,n,w,v) || (w && !allowed_power(d,&next)))return false;
        d->power=next;return true;
    }
    switch(a) {
    case 0x70180:case 0x70188:case 0x70190:case 0x701a4:case 0x7019c:case 0x701ac:break;
    default:return false;
    }
    if(!on) { if(!w)*v=0;return true; }
    if(!d->known || (w && !requested(&d->power)))return false;
    return w?kbl_plane_latch_write(&d->plane,a,n,*v):kbl_plane_latch_read(&d->plane,a,n,v);
}
bool kbl_display_domain_pipe(struct kbl_display_domain *d,bool e) {
    if(!ready(d) || !kbl_plane_latch_pipe(&d->plane,e))return false;
    if(!e && d->clock_mode==CLOCKED_EVENTS)d->clock_mode=UNSYNCHRONIZED;
    return true;
}
bool kbl_display_domain_vblank(struct kbl_display_domain *d) {
    return ready(d) && d->clock_mode==MANUAL_EVENTS && kbl_plane_latch_vblank(&d->plane);
}
bool kbl_display_domain_timing(struct kbl_display_domain *d,const struct kbl_progressive_timings *m,uint64_t phase) {
    if(!ready(d) || d->clock_mode==CLOCKED_EVENTS || !m || overlap(m,sizeof *m,d,sizeof *d))return false;
    struct kbl_vblank_timeline next;
    if(!kbl_vblank_timeline_init(&next,&d->plane,m,phase))return false;
    d->clock=next;d->clock_mode=CLOCKED_EVENTS;return true;
}
bool kbl_display_domain_advance(struct kbl_display_domain *d,uint64_t ticks) {
    if(!ready(d) || d->clock_mode!=CLOCKED_EVENTS)return false;
    uint64_t before=d->clock.events;
    if(!kbl_vblank_timeline_advance(&d->clock,ticks))return false;
    if(d->clock.events!=before)d->vblank_pending=true;
    return true;
}
bool kbl_display_domain_take_vblank(struct kbl_display_domain *d) {
    if(!d || !d->vblank_pending)return false;
    d->vblank_pending=false;
    return true;
}
bool kbl_display_domain_clock_lost(struct kbl_display_domain *d) {
    if(!d)return false;
    d->clock_mode=UNSYNCHRONIZED;return true;
}
bool kbl_display_domain_fetch(struct kbl_display_domain *d,struct gen9_gtt_window *g,
    struct guest_memory *m,unsigned row,void *out,size_t n,gen9_gtt_allow allow,void *ctx) {
    if(!ready(d) || d->clock_mode==UNSYNCHRONIZED || !m || overlap(m,sizeof *m,d,sizeof *d) || !out || !n ||
       overlap(out,n,d,sizeof *d) || !m->data || overlap(m->data,m->size,d,sizeof *d) ||
       !gen9_gtt_window_disjoint(g,d,sizeof *d))return false;
    return kbl_plane_latch_fetch(&d->plane,g,m,row,out,n,allow,ctx);
}
bool kbl_display_domain_frame(struct kbl_display_domain *d,struct gen9_gtt_window *g,
    struct guest_memory *m,void *out,size_t capacity,gen9_gtt_allow allow,void *ctx) {
    uint32_t width=0,height=0,control=0;
    if(!d || !g || !m || !m->data || !out || !allow ||
       overlap(out,capacity,d,sizeof *d) || overlap(out,capacity,m,sizeof *m) ||
       overlap(out,capacity,m->data,m->size) ||
       !kbl_display_domain_frame_info(d,&width,&height,&control))return false;
    (void)control;
    size_t row_bytes=(size_t)width*4,total;
    if(!width || !height || row_bytes/4!=width ||
       height>SIZE_MAX/row_bytes || (total=row_bytes*(size_t)height)>capacity)return false;
    unsigned char *staged=malloc(total);
    if(!staged)return false;
    for(unsigned row=0;row<height;row++) {
        if(!kbl_display_domain_fetch(d,g,m,row,staged+(size_t)row*row_bytes,
                                     row_bytes,allow,ctx)) {
            free(staged);return false;
        }
    }
    memcpy(out,staged,total);free(staged);return true;
}
bool kbl_display_domain_frame_info(const struct kbl_display_domain *d,
    uint32_t *width,uint32_t *height,uint32_t *control) {
    if(!d || !width || !height || !control || !d->known ||
       d->clock_mode==UNSYNCHRONIZED || !d->plane.pipe_enabled ||
       !(d->plane.active.control&0x80000000u))return false;
    *width=(d->plane.active.size&0x1fffu)+1;
    *height=((d->plane.active.size>>16)&0xfffu)+1;
    *control=d->plane.active.control;
    return true;
}
