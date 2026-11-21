#include "gen9_fences.h"
#include <string.h>
static bool valid(uint64_t v) {
    if(v&(UINT64_C(1)<<43 | 0xffc))return false;
    if(!(v&1))return true;
    if((v&0xfffff000)>((v>>32)&0xfffff000))return false;
    return (v&2) || ((((v>>32)&0x7ff)+1)%4==0);
}
static bool intersects(uint64_t v,uint64_t a,uint64_t end) {
    uint64_t lo=v&0xfffff000,hi=((v>>32)&0xfffff000)+4096;
    return (v&1) && a<hi && lo<end;
}
void gen9_fences_reset(struct gen9_fences *f,bool full) {
    if(f && full)memset(f,0,sizeof *f);
}
bool gen9_fences_access(struct gen9_fences *f,bool quiet,uint64_t o,unsigned n,bool w,uint32_t *v) {
    if(!f || !v || n!=4 || (o&3) || o<0x100000 || o>=0x100100)return false;
    uintptr_t x=(uintptr_t)v,y=(uintptr_t)f;
    if(x<=y?y-x<sizeof *v:x-y<sizeof *f)return false;
    unsigned id=(unsigned)(o-0x100000)/8,shift=(unsigned)(o&4)*8;
    if(!valid(f->value[id]))return false;
    if(!w){*v=(uint32_t)(f->value[id]>>shift);return true;}
    if(!quiet)return false;
    uint64_t next=(f->value[id]&~(UINT64_C(0xffffffff)<<shift))|((uint64_t)*v<<shift);
    if(!valid(next))return false;
    if(next&1)for(unsigned i=0;i<32;i++)if(i!=id) {
        if(!valid(f->value[i]) || intersects(f->value[i],next&0xfffff000,((next>>32)&0xfffff000)+4096))return false;
    }
    f->value[id]=next;return true;
}
bool gen9_fences_untiled(const struct gen9_fences *f,uint64_t a,size_t n) {
    if(!f || !n || a>=UINT64_C(0x100000000) || n>UINT64_C(0x100000000)-a)return false;
    for(unsigned i=0;i<32;i++)if(!valid(f->value[i]) || intersects(f->value[i],a,a+n))return false;
    return true;
}
bool gen9_fences_translate(const struct gen9_fences *f,uint64_t a,uint64_t *out) {
    if(!f || !out || a>=UINT64_C(0x100000000))return false;
    uintptr_t p=(uintptr_t)out,q=(uintptr_t)f;
    if(p<=q?q-p<sizeof *out:p-q<sizeof *f)return false;
    uint64_t match=0;
    for(unsigned i=0;i<32;i++) {
        uint64_t v=f->value[i];if(!valid(v))return false;
        if(intersects(v,a,a+1)){if(match)return false;match=v;}
    }
    if(!match){*out=a;return true;}
    uint64_t base=match&0xfffff000,end=((match>>32)&0xfffff000)+4096;
    uint64_t pitch=(((match>>32)&0x7ff)+1)*128;
    uint64_t relative=a-base,y=relative/pitch,x=relative%pitch;
    uint64_t height=(match&2)?32:8,width=(match&2)?128:512;
    uint64_t offset=(y/height)*pitch*height+(x/width)*4096;
    x%=width;y%=height;
    offset+=(match&2)?(x/16)*512+y*16+x%16:y*512+x;
    if(offset>=end-base)return false;
    *out=base+offset;return true;
}
