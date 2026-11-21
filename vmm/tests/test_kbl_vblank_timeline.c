#include "kbl_vblank_timeline.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PAIR(a,b) (((a)-1)|(((b)-1)<<16))
static bool allow(void *c,uint64_t a,size_t n,bool w){(void)c;return !w && a+n<=16384;}
int main(void) {
    struct kbl_progressive_timings m={PAIR(640,800),PAIR(640,800),PAIR(656,752),
                                    PAIR(480,525),PAIR(480,525),PAIR(490,492)};
    struct kbl_plane_latch p;kbl_plane_latch_init(&p,false);
    assert(kbl_plane_latch_write(&p,0x70188,4,1));assert(kbl_plane_latch_write(&p,0x70190,4,0));
    assert(kbl_plane_latch_write(&p,0x70180,4,0x84002000));assert(kbl_plane_latch_write(&p,0x7019c,4,0x40000));
    assert(kbl_plane_latch_pipe(&p,true));
    struct kbl_vblank_timeline t;
    assert(kbl_vblank_timeline_init(&t,&p,&m,0));
    assert(t.frame_ticks==420000 && t.vblank_tick==383856);
    struct gen9_gtt_window *g=gen9_gtt_window_create(2097152);assert(g);
    uint64_t pte=0x1001;assert(gen9_gtt_window_access(g,0x800000+64*8,8,true,&pte));
    pte=0x2001;assert(gen9_gtt_window_access(g,0x800000+128*8,8,true,&pte));
    unsigned char ram[16384]={0},out[4];struct guest_memory memory={ram,sizeof ram};
    memcpy(ram+4096,"AAAA",4);memcpy(ram+8192,"BBBB",4);
    assert(kbl_plane_latch_write(&p,0x7019c,4,0x80000));
    assert(kbl_vblank_timeline_advance(&t,383855) && t.events==0);
    assert(kbl_plane_latch_fetch(&p,g,&memory,0,out,4,allow,NULL) && !memcmp(out,"AAAA",4));
    assert(kbl_vblank_timeline_advance(&t,1) && t.events==1);
    assert(kbl_plane_latch_fetch(&p,g,&memory,0,out,4,allow,NULL) && !memcmp(out,"BBBB",4));
    assert(kbl_vblank_timeline_advance(&t,0) && t.events==1);
    assert(kbl_vblank_timeline_advance(&t,1) && t.events==1);
    assert(kbl_vblank_timeline_advance(&t,419999) && t.events==2 && t.phase==383856);
    assert(kbl_plane_latch_write(&p,0x7019c,4,0x40000));
    assert(kbl_vblank_timeline_advance(&t,420000) && t.events==3);
    assert(p.active.surface==0x40000);
    struct kbl_vblank_timeline saved=t;struct kbl_plane_latch old=p;
    assert(!kbl_vblank_timeline_advance(&t,420001));assert(!memcmp(&t,&saved,sizeof t) && !memcmp(&p,&old,sizeof p));
    assert(!kbl_vblank_timeline_advance(&t,UINT64_MAX));assert(!memcmp(&t,&saved,sizeof t));
    assert(kbl_plane_latch_pipe(&p,false));old=p;
    assert(!kbl_vblank_timeline_advance(&t,1));assert(!memcmp(&t,&saved,sizeof t) && !memcmp(&p,&old,sizeof p));
    assert(kbl_plane_latch_pipe(&p,true));
    /* Event count overflow must not consume a pending plane update. */
    t.events=UINT64_MAX;assert(kbl_plane_latch_write(&p,0x7019c,4,0x80000));old=p;saved=t;
    assert(!kbl_vblank_timeline_advance(&t,420000));assert(!memcmp(&t,&saved,sizeof t) && !memcmp(&p,&old,sizeof p));
    assert(kbl_plane_latch_vblank(&p));
    assert(kbl_vblank_timeline_init(&t,&p,&m,419999));
    assert(kbl_vblank_timeline_advance(&t,1) && t.phase==0 && t.events==0);
    /* Multiple valid modes and arbitrary subdivisions must give the same events. */
    const unsigned modes[][6]={{640,800,656,752,480,525},{1024,1344,1048,1184,768,806},{1920,2200,2008,2052,1080,1125}};
    for(unsigned i=0;i<3;i++) {
        const unsigned *v=modes[i];
        m=(struct kbl_progressive_timings){PAIR(v[0],v[1]),PAIR(v[0],v[1]),PAIR(v[2],v[3]),PAIR(v[4],v[5]),PAIR(v[4],v[5]),PAIR(v[4]+2,v[4]+4)};
        assert(kbl_vblank_timeline_init(&t,&p,&m,0));
        uint64_t frame=t.frame_ticks,elapsed=0;
        while(elapsed<frame*3) {
            uint64_t n=137;if(n>frame*3-elapsed)n=frame*3-elapsed;
            assert(kbl_vblank_timeline_advance(&t,n));elapsed+=n;
        }
        assert(t.phase==0 && t.events==3);
    }
    struct kbl_progressive_timings good=m;saved=t;
#define BAD() do {assert(!kbl_vblank_timeline_init(&t,&p,&m,0));assert(!memcmp(&t,&saved,sizeof t));m=good;} while(0)
    m.hblank^=1;BAD();m.vblank^=1;BAD();m.htotal|=1u<<29;BAD();m.vtotal|=1u<<12;BAD();
    m.hsync=PAIR(1920,2052);BAD();m.hsync=PAIR(2008,2200);BAD();m.vsync=PAIR(1080,1084);BAD();
    m.vtotal=PAIR(1080,1084);m.vblank=m.vtotal;m.vsync=PAIR(1081,1083);BAD();
    assert(!kbl_vblank_timeline_init(&t,&p,&m,t.frame_ticks));assert(!memcmp(&t,&saved,sizeof t));
    assert(!kbl_vblank_timeline_init((void *)&p,&p,&m,0));
    assert(!kbl_vblank_timeline_init(NULL,&p,&m,0));assert(!kbl_vblank_timeline_init(&t,NULL,&m,0));
    assert(!kbl_vblank_timeline_init(&t,&p,NULL,0));assert(!kbl_vblank_timeline_advance(NULL,1));
    gen9_gtt_window_destroy(g);
    puts("KBL progressive pixel-clock timeline drove vblank latch events and real pixel changes");
}
