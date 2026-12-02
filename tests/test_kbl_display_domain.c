#include "kbl_display_domain.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PAIR(a,b) (((a)-1)|(((b)-1)<<16))
static bool write_reg(struct kbl_display_domain *d,uint64_t a,uint32_t v) {
    return kbl_display_domain_access(d,a,4,true,&v);
}
static uint32_t read_reg(struct kbl_display_domain *d,uint64_t a) {
    uint32_t v=0xdeadbeef;assert(kbl_display_domain_access(d,a,4,false,&v));return v;
}
static bool allow(void *c,uint64_t a,size_t n,bool write) {
    unsigned *calls=c;++*calls;return !write && a<=16384 && n<=16384-a;
}
int main(void) {
    struct kbl_display_domain *d=kbl_display_domain_create();assert(d);
    struct kbl_progressive_timings timing={PAIR(640,800),PAIR(640,800),PAIR(656,752),
        PAIR(480,525),PAIR(480,525),PAIR(490,492)};
    assert(!kbl_display_domain_timing(d,&timing,0));
    assert(!kbl_display_domain_advance(d,1));
    const unsigned addresses[]={0x70180,0x70188,0x70190,0x701a4,0x7019c,0x701ac};
    for(unsigned i=0;i<6;i++) {
        assert(read_reg(d,addresses[i])==0);assert(write_reg(d,addresses[i],~0u));
        assert(read_reg(d,addresses[i])==0);
    }
    uint32_t v=123;
    assert(!kbl_display_domain_access(d,0x70184,4,false,&v));assert(v==123);
    assert(!kbl_display_domain_access(d,0x70180,8,false,&v));assert(v==123);
    assert(!kbl_display_domain_access(d,0x70180,4,false,(uint32_t *)d));
    struct kbl_plane_latch plane;kbl_plane_latch_init(&plane,false);
    assert(!kbl_display_domain_bind(d,&plane));
    assert(write_reg(d,0x45404,2));assert(kbl_display_domain_complete(d,KBL_MISC,true));
    assert(read_reg(d,0x701ac)==0); /* Misc I/O power is not PG1. */
    assert(write_reg(d,0x45404,0));assert(kbl_display_domain_complete(d,KBL_MISC,false));
    assert(kbl_display_domain_fuses(d,true,false));
    assert(write_reg(d,0x45404,1u<<29));
    assert(read_reg(d,0x701ac)==0);assert(write_reg(d,0x7019c,0x40000));
    assert(kbl_display_domain_complete(d,KBL_PW1,true));
    assert(!kbl_display_domain_access(d,0x701ac,4,false,&v));assert(v==123);
    assert(!write_reg(d,0x7019c,0));
    assert(!write_reg(d,0x45404,0)); /* Unknown plane state is not known quiescence. */
    struct kbl_plane_latch bad=plane;bad.programmed.stride=513;
    assert(!kbl_display_domain_bind(d,&bad));
    assert(kbl_display_domain_bind(d,&plane));assert(!kbl_display_domain_bind(d,&plane));
    assert(read_reg(d,0x701ac)==0); /* Off/pending writes were never replayed. */
    assert(write_reg(d,0x70180,0x84002000));assert(write_reg(d,0x70188,1));
    assert(write_reg(d,0x70190,3));assert(write_reg(d,0x7019c,0x40000));
    assert(kbl_display_domain_pipe(d,true));
    struct gen9_gtt_window *g=gen9_gtt_window_create(2097152);assert(g);
    uint64_t pte=4097;assert(gen9_gtt_window_access(g,0x800000+64*8,8,true,&pte));
    unsigned char ram[16384]={0},out[16];memset(ram+4096,'A',16);
    struct guest_memory mem={ram,sizeof ram};unsigned calls=0;
    assert(kbl_display_domain_fetch(d,g,&mem,0,out,sizeof out,allow,&calls));
    assert(calls && !memcmp(out,ram+4096,16));
    unsigned char frame[16];
    assert(kbl_display_domain_frame(d,g,&mem,frame,sizeof frame,allow,&calls));
    assert(!memcmp(frame,ram+4096,16));
    memset(frame,0x77,sizeof frame);
    assert(!kbl_display_domain_frame(d,g,&mem,frame,sizeof frame-1,allow,&calls));
    for(unsigned i=0;i<sizeof frame;i++)assert(frame[i]==0x77);
    unsigned before_calls=calls;
    assert(!kbl_display_domain_fetch(d,g,&mem,0,d,16,allow,&calls));assert(calls==before_calls);
    assert(!kbl_display_domain_fetch(d,g,(struct guest_memory *)d,0,out,16,allow,&calls));
    struct guest_memory alias={(unsigned char *)d,1};
    assert(!kbl_display_domain_fetch(d,g,&alias,0,out,16,allow,&calls));assert(calls==before_calls);
    pte=8193;assert(gen9_gtt_window_access(g,0x800000+128*8,8,true,&pte));
    memset(ram+8192,'B',16);assert(write_reg(d,0x7019c,0x80000));
    assert(kbl_display_domain_fetch(d,g,&mem,0,out,16,allow,&calls));assert(out[0]=='A');
    assert(kbl_display_domain_vblank(d));
    assert(kbl_display_domain_fetch(d,g,&mem,0,out,16,allow,&calls));assert(out[0]=='B');
    assert(kbl_display_domain_timing(d,&timing,0));
    assert(!kbl_display_domain_timing(d,&timing,1));
    assert(!kbl_display_domain_vblank(d));
    assert(write_reg(d,0x7019c,0x40000));
    assert(kbl_display_domain_advance(d,383855));
    assert(!kbl_display_domain_take_vblank(d));
    assert(kbl_display_domain_fetch(d,g,&mem,0,out,16,allow,&calls));assert(!memcmp(out,ram+8192,16));
    assert(kbl_display_domain_advance(d,1));
    assert(kbl_display_domain_take_vblank(d));
    assert(!kbl_display_domain_take_vblank(d));
    assert(kbl_display_domain_fetch(d,g,&mem,0,out,16,allow,&calls));assert(!memcmp(out,ram+4096,16));
    assert(write_reg(d,0x7019c,0x80000));assert(kbl_display_domain_advance(d,0));
    assert(!kbl_display_domain_advance(d,420001));assert(read_reg(d,0x701ac)==0x40000);
    assert(kbl_display_domain_advance(d,420000));assert(read_reg(d,0x701ac)==0x80000);
    assert(kbl_display_domain_pipe(d,true));assert(kbl_display_domain_advance(d,0));
    assert(write_reg(d,0x7019c,0x40000));
    assert(kbl_display_domain_clock_lost(d));
    assert(!kbl_display_domain_advance(d,1));assert(!kbl_display_domain_vblank(d));
    memset(out,0x77,sizeof out);before_calls=calls;
    assert(!kbl_display_domain_fetch(d,g,&mem,0,out,16,allow,&calls));
    assert(calls==before_calls && out[0]==0x77 && out[15]==0x77);
    assert(read_reg(d,0x701ac)==0x80000);
    struct kbl_progressive_timings bad_timing=timing;bad_timing.hblank^=1;
    assert(!kbl_display_domain_timing(d,&bad_timing,0));
    assert(!kbl_display_domain_timing(d,&timing,420000));
    assert(!kbl_display_domain_timing(d,(const struct kbl_progressive_timings *)d,0));
    assert(!kbl_display_domain_timing(d,NULL,0));assert(!kbl_display_domain_advance(d,1));
    assert(kbl_display_domain_timing(d,&timing,383855));
    assert(kbl_display_domain_advance(d,1));assert(read_reg(d,0x701ac)==0x40000);
    assert(kbl_display_domain_pipe(d,false));assert(kbl_display_domain_pipe(d,true));
    assert(!kbl_display_domain_advance(d,1));assert(!kbl_display_domain_vblank(d));
    before_calls=calls;
    assert(!kbl_display_domain_fetch(d,g,&mem,0,out,16,allow,&calls));assert(calls==before_calls);
    assert(kbl_display_domain_timing(d,&timing,0));
    /* Conservative supported shutdown: no active pipe/plane/pending flip. */
    assert(!write_reg(d,0x45404,0));assert(!kbl_display_domain_external(d,128));
    assert(write_reg(d,0x70180,0));assert(write_reg(d,0x7019c,0x40000));
    assert(kbl_display_domain_pipe(d,false));
    assert(write_reg(d,0x45400,1u<<29));assert(write_reg(d,0x45404,0));
    assert(!kbl_display_domain_complete(d,KBL_PW1,false)); /* BIOS still holds. */
    assert(write_reg(d,0x45400,0));assert(read_reg(d,0x701ac)==0x40000);
    assert(!write_reg(d,0x70180,0x84002000)); /* No restart during power-down. */
    assert(kbl_display_domain_complete(d,KBL_PW1,false));assert(read_reg(d,0x701ac)==0);
    memset(out,0x5a,sizeof out);calls=0;
    assert(!kbl_display_domain_fetch(d,g,&mem,0,out,sizeof out,allow,&calls));
    assert(calls==0 && out[0]==0x5a && out[15]==0x5a);
    assert(!kbl_display_domain_pipe(d,true));assert(!kbl_display_domain_vblank(d));
    assert(!kbl_display_domain_advance(d,420000));
    assert(write_reg(d,0x7019c,0x80000));
    assert(write_reg(d,0x45404,1u<<29));assert(kbl_display_domain_complete(d,KBL_PW1,true));
    assert(!kbl_display_domain_access(d,0x701ac,4,false,&v));assert(v==123);
    assert(!kbl_display_domain_fetch(d,g,&mem,0,out,sizeof out,allow,&calls));assert(calls==0);
    assert(kbl_display_domain_bind(d,&plane));assert(read_reg(d,0x701ac)==0);
    assert(kbl_display_domain_pipe(d,true));assert(!kbl_display_domain_advance(d,1));
    assert(kbl_display_domain_timing(d,&timing,0));assert(kbl_display_domain_advance(d,1));
    assert(!kbl_display_domain_access(d,0x70180,4,false,&v)); /* Buffered readback still unsupported. */
    assert(!kbl_display_domain_access(NULL,0x45400,4,false,&v));
    gen9_gtt_window_destroy(g);kbl_display_domain_destroy(d);
    puts("KBL clocked/power-gated plane, exact-edge pixels and stale phase/state rejection passed");
}
