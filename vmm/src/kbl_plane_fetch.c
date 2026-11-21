#include "kbl_plane_fetch.h"
#include <string.h>
static bool overlap(const void *a,size_t n,const void *b,size_t k) {
    uintptr_t x=(uintptr_t)a,y=(uintptr_t)b;
    return x<=y?y-x<n:x-y<k;
}
bool kbl_plane_fetch_line(const struct kbl_plane_snapshot *s,struct gen9_gtt_window *g,
                          struct guest_memory *m,unsigned row,void *out,size_t capacity,
                          gen9_gtt_allow allow,void *context) {
    if(!s || !g || !m || !m->data || !out || !allow)return false;
    /* Active enabled 8:8:8:8 source with plane gamma bypass. No unsupported
     * transform is silently accepted. RGB/BGR ordering is preserved verbatim. */
    if((s->control&~(1u<<20))!=0x84002000 || (s->size&~0x0fff1fffu) ||
       (s->offset&~0x1fff1fffu) || !s->stride || s->stride>512 ||
       (s->surface&0x3ffff))return false;
    unsigned width=(s->size&0x1fff)+1,height=((s->size>>16)&0xfff)+1;
    unsigned x=s->offset&0x1fff,y=s->offset>>16;
    size_t bytes=(size_t)width*4,pitch=(size_t)s->stride*64;
    if(row>=height || width+x>8192 || height+y>4096 ||
       (size_t)(width+x)*4>pitch || capacity<bytes)return false;
    if(overlap(out,bytes,s,sizeof *s) || overlap(out,bytes,m,sizeof *m) ||
       overlap(out,bytes,m->data,m->size) || overlap(s,sizeof *s,m->data,m->size) ||
       !gen9_gtt_window_disjoint(g,out,bytes) ||
       !gen9_gtt_window_disjoint(g,s,sizeof *s) ||
       !gen9_gtt_window_disjoint(g,m,sizeof *m))return false;
    uint64_t address=(uint64_t)s->surface+(uint64_t)(y+row)*pitch+(uint64_t)x*4;
    /* No wrapped graphics addresses. Reject unsupported geometry as a whole,
     * even if the requested early row alone would still be in range. */
    uint64_t end=(uint64_t)s->surface+(uint64_t)(y+height-1)*pitch+(uint64_t)(x+width)*4;
    if(end>UINT64_C(0x100000000))return false;
    unsigned char staged[32768];
    for(size_t done=0;done<bytes;) {
        size_t chunk=bytes-done;if(chunk>4096)chunk=4096;
        if(!gen9_gtt_window_transfer(g,m,address+done,staged+done,chunk,false,allow,context))return false;
        done+=chunk;
    }
    memcpy(out,staged,bytes);
    return true;
}
