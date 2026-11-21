#include "kbl_vblank_timeline.h"
static bool overlap(const void *a,size_t n,const void *b,size_t k) {
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return x<=y?y-x<n:x-y<k;
}
static bool plane_ready(struct kbl_plane_latch *p) {
    uint32_t live;
    return p && p->pipe_enabled && kbl_plane_latch_read(p,0x701ac,4,&live);
}
static unsigned low(uint32_t v){return (v&0x1fff)+1;}
static unsigned high(uint32_t v){return ((v>>16)&0x1fff)+1;}
bool kbl_vblank_timeline_init(struct kbl_vblank_timeline *t,struct kbl_plane_latch *p,
                              const struct kbl_progressive_timings *m,uint64_t phase) {
    if(!t || !m || !plane_ready(p) || overlap(t,sizeof *t,p,sizeof *p) ||
       overlap(t,sizeof *t,m,sizeof *m))return false;
    if((m->htotal&~0x1fff1fffu) || (m->hsync&~0x1fff1fffu) ||
       (m->vtotal&~0x1fff0fffu) || (m->vsync&~0x1fff1fffu) ||
       m->hblank!=m->htotal || m->vblank!=m->vtotal)return false;
    unsigned ha=low(m->htotal),ht=high(m->htotal),hs=low(m->hsync),he=high(m->hsync);
    unsigned va=low(m->vtotal),vt=high(m->vtotal),vs=low(m->vsync),ve=high(m->vsync);
    if(ha<64 || hs<=ha || he<=hs || he>=ht || vs<=va || ve<=vs || ve>=vt || vt-va<5)return false;
    uint64_t frame=(uint64_t)ht*vt;
    if(phase>=frame)return false;
    /* Start-of-vblank is the leading HSYNC edge on the last active line,
     * not horizontal pixel zero on the first nominal blank line. */
    *t=(struct kbl_vblank_timeline){p,frame,(uint64_t)(va-1)*ht+hs,phase,0};
    return true;
}
bool kbl_vblank_timeline_advance(struct kbl_vblank_timeline *t,uint64_t ticks) {
    if(!t || !t->frame_ticks || t->frame_ticks>UINT64_C(8192)*8192 ||
       !t->vblank_tick || t->vblank_tick>=t->frame_ticks || t->phase>=t->frame_ticks ||
       ticks>t->frame_ticks || !plane_ready(t->plane) ||
       overlap(t,sizeof *t,t->plane,sizeof *t->plane))return false;
    uint64_t distance=(t->vblank_tick+t->frame_ticks-t->phase)%t->frame_ticks;
    if(!distance)distance=t->frame_ticks;
    bool event=ticks>=distance;
    if(event && t->events==UINT64_MAX)return false;
    if(event && !kbl_plane_latch_vblank(t->plane))return false;
    t->phase=(t->phase+ticks)%t->frame_ticks;
    if(event)t->events++;
    return true;
}
