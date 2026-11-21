#include "kbl_plane_fetch.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct policy { unsigned calls; uint64_t deny; };
static bool allow(void *ctx,uint64_t address,size_t size,bool write) {
    struct policy *p=ctx;assert(!write && size && size<=4096);p->calls++;
    return p->deny==UINT64_MAX || address+size<=p->deny || address>=p->deny+4096;
}
int main(void) {
    struct gen9_gtt_window *g=gen9_gtt_window_create(2097152);assert(g);
    static unsigned char ram[65536],out[32784],expected[32768];
    struct guest_memory m={ram,sizeof ram};
    for(unsigned i=0;i<sizeof ram;i++)ram[i]=(unsigned char)(i*17+(i>>8));
    for(unsigned i=0;i<10;i++) {
        uint64_t pte=(uint64_t)(10-i)*4096+1;
        assert(gen9_gtt_window_access(g,0x800000+(64+i)*8,8,true,&pte));
    }
    struct policy p={0,UINT64_MAX};
    struct kbl_plane_snapshot s={0x84002000,65,(2u<<16)|1024,(1u<<16)|3,0x40000};
    /* Independent direct physical lookup: reverse-mapped pages, offset+panning. */
    for(unsigned i=0;i<4100;i++) {
        unsigned a=2*4160+12+i;
        expected[i]=ram[(10-a/4096)*4096+a%4096];
    }
    memset(out,0xcc,sizeof out);
    assert(kbl_plane_fetch_line(&s,g,&m,1,out,sizeof out,allow,&p));
    assert(!memcmp(out,expected,4100));assert(out[4100]==0xcc && p.calls>=2);
    struct kbl_plane_snapshot good=s;
    /* All rejected configurations preserve every byte, not just the prefix. */
#define REJECT() do { memset(out,0xcc,sizeof out);assert(!kbl_plane_fetch_line(&s,g,&m,1,out,sizeof out,allow,&p));for(unsigned j=0;j<sizeof out;j++)assert(out[j]==0xcc);s=good; } while(0)
    s.control=0;REJECT();
    s.control|=1;REJECT(); /* rotation */
    s.control|=1u<<10;REJECT(); /* tiled */
    s.control|=1u<<15;REJECT(); /* compression */
    s.control^=1u<<13;REJECT(); /* plane gamma */
    s.control|=1u<<30;REJECT(); /* pipe gamma */
    s.control^=1u<<24;REJECT(); /* unsupported format */
    s.stride=0;REJECT();s.stride=1024;REJECT();s.stride=513;REJECT();
    s.stride=64;REJECT(); /* row including offset wider than pitch */
    s.size|=1u<<28;REJECT();s.size|=1u<<13;REJECT();
    s.offset|=1u<<29;REJECT();s.offset|=1u<<13;REJECT();
    s.offset=4094u<<16;REJECT();s.offset=8191;REJECT();
    s.surface=0x41000;REJECT();s.surface|=8;REJECT();
    assert(!kbl_plane_fetch_line(&s,g,&m,3,out,sizeof out,allow,&p));
    assert(!kbl_plane_fetch_line(&s,g,&m,1,out,4099,allow,&p));
    /* Unknown and invalid later pages must not publish an incomplete row. */
    s.surface=0x80000;REJECT();
    uint64_t pte=0;assert(gen9_gtt_window_access(g,0x800000+67*8,8,true,&pte));REJECT();
    pte=0x100001;assert(gen9_gtt_window_access(g,0x800000+67*8,8,true,&pte));REJECT();
    pte=0x7001;assert(gen9_gtt_window_access(g,0x800000+67*8,8,true,&pte));
    p.deny=0x7000;p.calls=0;REJECT();assert(p.calls>=2);p.deny=UINT64_MAX;
    /* Fail after an earlier complete transfer chunk, not merely at the second
     * page preflight within the first chunk. Catch premature publication. */
    s=(struct kbl_plane_snapshot){0x84002000,129,0x107ff,0x10003,0x40000};
    memset(out,0xcc,sizeof out);p.deny=0x4000;p.calls=0;
    assert(!kbl_plane_fetch_line(&s,g,&m,1,out,sizeof out,allow,&p));
    assert(p.calls>=3);
    for(unsigned j=0;j<sizeof out;j++)assert(out[j]==0xcc);
    p.deny=UINT64_MAX;
    pte=0;assert(gen9_gtt_window_access(g,0x800000+70*8,8,true,&pte));
    assert(!kbl_plane_fetch_line(&s,g,&m,1,out,sizeof out,allow,&p));
    for(unsigned j=0;j<sizeof out;j++)assert(out[j]==0xcc);
    pte=0x4001;assert(gen9_gtt_window_access(g,0x800000+70*8,8,true,&pte));
    s=good;
    /* Subsequent reads observe changed RAM; no invented scanout cache. */
    ram[0x7000]=0x81;
    s.control|=1u<<20; /* alternate byte order is returned raw */
    assert(kbl_plane_fetch_line(&s,g,&m,1,out,sizeof out,allow,&p));
    assert(out[12288-8332]==0x81);
    /* Maximum linear row and dimensions; full 8-page gather. */
    s=(struct kbl_plane_snapshot){0x84002000,512,0x0fff1fff,0,0x40000};
    assert(kbl_plane_fetch_line(&s,g,&m,0,out,sizeof out,allow,&p));
    for(unsigned i=0;i<32768;i++)assert(out[i]==ram[(10-i/4096)*4096+i%4096]);
    s=(struct kbl_plane_snapshot){0x84002000,1,0,0,0x40000};
    memset(out,0xcc,sizeof out);
    assert(kbl_plane_fetch_line(&s,g,&m,0,out,4,allow,&p));
    assert(!memcmp(out,ram+0xa000,4) && out[4]==0xcc);
    s=good;s.surface=0xfffc0000;s.size=0x0fff0400;REJECT();
    s=good;
    unsigned char saved[sizeof ram];memcpy(saved,ram,sizeof ram);
    assert(!kbl_plane_fetch_line(&s,g,&m,1,ram,4100,allow,&p));assert(!memcmp(saved,ram,sizeof ram));
    assert(!kbl_plane_fetch_line(&s,g,&m,1,&s,4100,allow,&p));assert(!memcmp(&s,&good,sizeof s));
    assert(!kbl_plane_fetch_line(&s,g,&m,1,&m,4100,allow,&p));
    assert(!kbl_plane_fetch_line(&s,g,&m,1,g,4100,allow,&p));
    assert(!kbl_plane_fetch_line(NULL,g,&m,1,out,sizeof out,allow,&p));
    assert(!kbl_plane_fetch_line(&s,NULL,&m,1,out,sizeof out,allow,&p));
    assert(!kbl_plane_fetch_line(&s,g,NULL,1,out,sizeof out,allow,&p));
    assert(!kbl_plane_fetch_line(&s,g,&m,1,NULL,sizeof out,allow,&p));
    assert(!kbl_plane_fetch_line(&s,g,&m,1,out,sizeof out,NULL,&p));
    gen9_gtt_window_destroy(g);
    puts("KBL active-plane linear pixel fetch, GGTT reads and failure isolation passed");
}
