#include "gen9_gtt.h"
#include <string.h>

bool gen9_gtt_decode(uint64_t pte,unsigned offset,uint64_t *physical) {
    if(!physical || offset>=4096 || !(pte&1))return false;
    *physical=(pte&0x7ffffff000ULL)|offset;
    return true;
}
static bool overlap(uintptr_t a,size_t n,uintptr_t b,size_t k) {
    return a<=b?b-a<n:a-b<k;
}
bool gen9_gtt_transfer(struct guest_memory *m,const uint64_t *entries,size_t count,
                      uint64_t graphics,void *buffer,size_t bytes,bool write,
                      gen9_gtt_allow allow,void *context) {
    if(!m || !m->data || !entries || ((uintptr_t)entries&7) || !count || count>1048576 ||
       !buffer || !bytes || bytes>4096 || !allow)return false;
    uint64_t extent=(uint64_t)count*4096;
    if(graphics>=extent || bytes>extent-graphics)return false;
    if(overlap((uintptr_t)buffer,bytes,(uintptr_t)m->data,m->size) ||
       overlap((uintptr_t)entries,count*8,(uintptr_t)m->data,m->size) ||
       (!write && overlap((uintptr_t)buffer,bytes,(uintptr_t)entries,count*8)))return false;
    struct {uint8_t *ram;size_t bytes;} plan[2];unsigned used=0;
    size_t remaining=bytes;uint64_t cursor=graphics;
    while(remaining) {
        unsigned offset=(unsigned)(cursor&4095);size_t chunk=4096-offset;
        if(chunk>remaining)chunk=remaining;
        uint64_t physical;
        if(!gen9_gtt_decode(entries[cursor>>12],offset,&physical))return false;
        uint8_t *ram=guest_ptr(m,physical,chunk);
        if(!ram || !allow(context,physical,chunk,write))return false;
        plan[used].ram=ram;plan[used].bytes=chunk;used++;
        cursor+=chunk;remaining-=chunk;
    }
    /* Snapshot, policy and RAM stay frozen throughout validation and copy. */
    uint8_t *host=buffer;
    for(unsigned i=0;i<used;i++) {
        if(write)memcpy(plan[i].ram,host,plan[i].bytes);
        else memcpy(host,plan[i].ram,plan[i].bytes);
        host+=plan[i].bytes;
    }
    return true;
}
