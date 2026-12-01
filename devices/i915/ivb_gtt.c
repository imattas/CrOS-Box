#include "ivb_gtt.h"
#include <string.h>
/* Ivy Bridge PRM Volume 1 Part 2, 2.1.1-2.1.2: one dword per 4 KiB,
 * physical bits 39:32 in PTE bits 11:4, attributes in bits 3:1. */
bool ivb_gtt_decode(uint32_t pte,unsigned offset,struct ivb_gtt_address *out) {
    if(!out || offset>=4096 || !(pte&1))return false;
    *out=(struct ivb_gtt_address){(pte&0xfffff000u)|((uint64_t)(pte&0xff0)<<28)|offset,
                                  (uint8_t)(pte&14)};
    return true;
}
static bool overlap(uintptr_t a,size_t n,uintptr_t b,size_t k) {
    return a<=b?b-a<n:a-b<k;
}
bool ivb_gtt_transfer(struct guest_memory *m,const uint32_t *entries,size_t count,
                      uint64_t graphics,void *buffer,size_t bytes,bool write,
                      ivb_gtt_allow allow,void *context) {
    if(!m || !m->data || !entries || ((uintptr_t)entries&3) || !count || count>524288 ||
       !buffer || !bytes || bytes>4096 || !allow)return false;
    uint64_t extent=(uint64_t)count*4096;
    if(graphics>=extent || bytes>extent-graphics)return false;
    if(overlap((uintptr_t)buffer,bytes,(uintptr_t)m->data,m->size) ||
       overlap((uintptr_t)entries,count*4,(uintptr_t)m->data,m->size) ||
       (!write && overlap((uintptr_t)buffer,bytes,(uintptr_t)entries,count*4)))return false;
    struct {uint8_t *ram;size_t bytes;} plan[2];unsigned used=0;
    size_t remaining=bytes;uint64_t cursor=graphics;
    while(remaining) {
        unsigned offset=(unsigned)(cursor&4095);size_t chunk=4096-offset;
        if(chunk>remaining)chunk=remaining;
        struct ivb_gtt_address address;
        if(!ivb_gtt_decode(entries[cursor>>12],offset,&address))return false;
        uint8_t *ram=guest_ptr(m,address.physical,chunk);
        if(!ram || !allow(context,address.physical,chunk,write,address.attributes))return false;
        plan[used].ram=ram;plan[used].bytes=chunk;used++;
        cursor+=chunk;remaining-=chunk;
    }
    /* Frozen snapshot/RAM: all authorization and RAM spans preflighted. */
    uint8_t *host=buffer;
    for(unsigned i=0;i<used;i++) {
        if(write)memcpy(plan[i].ram,host,plan[i].bytes);
        else memcpy(host,plan[i].ram,plan[i].bytes);
        host+=plan[i].bytes;
    }
    return true;
}
