#include "gen8_ppgtt.h"
#include <string.h>

#define PHYS_MASK UINT64_C(0x0000007fffffffff)
#define VA_MASK   UINT64_C(0x0000ffffffffffff)
#define PRESENT   UINT64_C(1)
#define HUGE      UINT64_C(1)<<7

static bool read64(const struct guest_memory *m,uint64_t a,uint64_t *v) {
    if(!m || !m->data || !v || a>m->size || 8>m->size-a)return false;
    memcpy(v,m->data+a,8);return true;
}
bool gen8_ppgtt_translate(const struct guest_memory *m,uint64_t root,
                          uint64_t va,uint64_t *physical) {
    if(!m || !m->data || !physical || (root&0xfff) || va&~VA_MASK)return false;
    uint64_t entry,base=root;
    const unsigned shifts[4]={39,30,21,12};
    for(unsigned level=0;level<4;level++) {
        uint64_t index=(va>>shifts[level])&0x1ff;
        if(base>UINT64_MAX-index*8 || !read64(m,base+index*8,&entry))return false;
        if(!(entry&PRESENT) || (level<3 && (entry&HUGE)))return false;
        uint64_t address=entry&PHYS_MASK&~UINT64_C(0xfff);
        if(address>=UINT64_C(1)<<39 || (entry&~(PHYS_MASK|UINT64_C(0xfff))))return false;
        if(level<3) { base=address; if(!base || (base&0xfff))return false; }
        else {
            uint64_t result=address+(va&0xfff);
            if(result<address || result>=UINT64_C(1)<<39)return false;
            *physical=result;return true;
        }
    }
    return false;
}
