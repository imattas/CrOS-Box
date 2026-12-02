#include "kbl_plane_latch.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static bool allow(void *c,uint64_t a,size_t n,bool w){(void)c;return !w && a+n<=16384;}
int main(void) {
    struct kbl_plane_latch p; kbl_plane_latch_init(&p,false);
    struct gen9_gtt_window *g=gen9_gtt_window_create(2097152);assert(g);
    unsigned char ram[16384]={0},out[16];struct guest_memory m={ram,sizeof ram};
    uint64_t pte=0x1001;assert(gen9_gtt_window_access(g,0x800000+64*8,8,true,&pte));
    pte=0x2001;assert(gen9_gtt_window_access(g,0x800000+128*8,8,true,&pte));
    memcpy(ram+4096,"AAAABBBBCCCCDDDD",16);memcpy(ram+8192,"EEEEFFFFGGGGHHHH",16);
    assert(kbl_plane_latch_write(&p,0x70188,4,1));
    assert(kbl_plane_latch_write(&p,0x70190,4,1)); /* width 2 */
    assert(kbl_plane_latch_write(&p,0x70180,4,0x84002000));
    assert(kbl_plane_latch_write(&p,0x7019c,4,0x40000));
    uint32_t live=99;assert(kbl_plane_latch_read(&p,0x701ac,4,&live) && live==0x40000);
    assert(!kbl_plane_latch_fetch(&p,g,&m,0,out,sizeof out,allow,NULL));
    assert(!kbl_plane_latch_vblank(&p)); /* no invented event on stopped pipe */
    assert(kbl_plane_latch_pipe(&p,true));
    memset(out,0xcc,sizeof out);
    assert(kbl_plane_latch_fetch(&p,g,&m,0,out,sizeof out,allow,NULL));
    assert(!memcmp(out,"AAAABBBB",8) && out[8]==0xcc);
    /* Size requires arming; offset does not. */
    assert(kbl_plane_latch_write(&p,0x70190,4,0));
    assert(kbl_plane_latch_write(&p,0x701a4,4,1));
    assert(kbl_plane_latch_fetch(&p,g,&m,0,out,sizeof out,allow,NULL) && !memcmp(out,"AAAABBBB",8));
    assert(kbl_plane_latch_vblank(&p));
    assert(kbl_plane_latch_fetch(&p,g,&m,0,out,sizeof out,allow,NULL) && !memcmp(out,"BBBBCCCC",8));
    assert(p.active.size==1 && p.programmed.size==0);
    /* A surface write arms pending size but does not prematurely change pixels. */
    assert(kbl_plane_latch_write(&p,0x7019c,4,0x80000));
    assert(kbl_plane_latch_read(&p,0x701ac,4,&live) && live==0x40000);
    struct kbl_plane_latch saved=p;
    assert(!kbl_plane_latch_write(&p,0x701a4,4,0));assert(!memcmp(&p,&saved,sizeof p));
    assert(!kbl_plane_latch_write(&p,0x7019c,4,0x40000));assert(!memcmp(&p,&saved,sizeof p));
    assert(kbl_plane_latch_fetch(&p,g,&m,0,out,sizeof out,allow,NULL) && !memcmp(out,"BBBBCCCC",8));
    assert(kbl_plane_latch_vblank(&p));
    memset(out,0xcc,sizeof out);
    assert(kbl_plane_latch_read(&p,0x701ac,4,&live) && live==0x80000);
    assert(kbl_plane_latch_fetch(&p,g,&m,0,out,sizeof out,allow,NULL));
    assert(!memcmp(out,"FFFF",4) && out[4]==0xcc);
    /* An unarmed disable stays pending until SURF arms it. */
    assert(kbl_plane_latch_write(&p,0x70180,4,0));assert(kbl_plane_latch_vblank(&p));
    assert(p.active.control==0x84002000);
    assert(kbl_plane_latch_write(&p,0x7019c,4,0x80000));assert(kbl_plane_latch_vblank(&p));
    assert(p.active.control==0);
    memset(out,0xcc,sizeof out);assert(!kbl_plane_latch_fetch(&p,g,&m,0,out,sizeof out,allow,NULL));
    for(unsigned i=0;i<sizeof out;i++)assert(out[i]==0xcc);
    /* Disabled plane: offset/surface update immediately, control self-arms
     * but still waits for vblank while the pipe runs. */
    assert(kbl_plane_latch_write(&p,0x701a4,4,0));assert(p.active.offset==0);
    assert(kbl_plane_latch_write(&p,0x70180,4,0x84002000));assert(!p.active.control && p.armed);
    assert(kbl_plane_latch_write(&p,0x7019c,4,0x40000));
    assert(kbl_plane_latch_read(&p,0x701ac,4,&live) && live==0x40000);
    assert(kbl_plane_latch_vblank(&p));assert(p.active.control==0x84002000);
    /* Stopping the pipe applies an armed update, without claiming flip done. */
    assert(kbl_plane_latch_write(&p,0x7019c,4,0x80000));
    assert(kbl_plane_latch_pipe(&p,false));assert(p.active.surface==0x80000 && !p.armed);
    assert(kbl_plane_latch_write(&p,0x70190,4,1));assert(p.active.size==0); /* still requires arming */
    assert(kbl_plane_latch_write(&p,0x7019c,4,0x40000));assert(p.active.size==1);
    /* Rejections never change either bank or output. */
    saved=p;
    const unsigned bad[][3]={{0x70180,4,0x84002200},{0x70188,4,513},{0x70190,4,0x10000000},
      {0x701a4,4,0x20000000},{0x7019c,4,0x41000},{0x701ac,4,0},{0x70180,2,0},{0x70181,4,0},{0x71180,4,0}};
    for(unsigned i=0;i<sizeof bad/sizeof *bad;i++) {
        assert(!kbl_plane_latch_write(&p,bad[i][0],bad[i][1],bad[i][2]));assert(!memcmp(&p,&saved,sizeof p));
    }
    live=123;assert(!kbl_plane_latch_read(&p,0x70180,4,&live) && live==123);
    assert(!kbl_plane_latch_read(&p,0x701ac,8,&live) && live==123);
    assert(!kbl_plane_latch_read(&p,0x701ac,4,&p.programmed.control));assert(!memcmp(&p,&saved,sizeof p));
    assert(kbl_plane_latch_pipe(&p,true));saved=p;
    assert(!kbl_plane_latch_fetch(&p,g,&m,0,&p.programmed,8,allow,NULL));assert(!memcmp(&p,&saved,sizeof p));
    assert(!kbl_plane_latch_write(NULL,0x70180,4,0));assert(!kbl_plane_latch_vblank(NULL));
    assert(!kbl_plane_latch_pipe(NULL,false));assert(!kbl_plane_latch_read(&p,0x701ac,4,NULL));
    /* Applying an address is not evidence of successful memory fetching. */
    assert(kbl_plane_latch_write(&p,0x7019c,4,0xc0000));assert(kbl_plane_latch_vblank(&p));
    assert(kbl_plane_latch_read(&p,0x701ac,4,&live) && live==0xc0000);
    memset(out,0xcc,sizeof out);assert(!kbl_plane_latch_fetch(&p,g,&m,0,out,sizeof out,allow,NULL));
    for(unsigned i=0;i<sizeof out;i++)assert(out[i]==0xcc);
    saved=p;p.surface_pending=true;p.armed=false;
    assert(!kbl_plane_latch_vblank(&p));assert(!kbl_plane_latch_pipe(&p,false));p=saved;
    struct kbl_plane_latch fresh;kbl_plane_latch_init(&fresh,true);
    assert(!fresh.active.control && !fresh.active.surface && !fresh.armed);
    gen9_gtt_window_destroy(g);
    puts("KBL plane arming, independent offset latch, live surface and real pixel transitions passed");
}
