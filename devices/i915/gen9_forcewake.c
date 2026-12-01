#include "gen9_forcewake.h"
#include <string.h>
static bool valid(const struct gen9_forcewake *f) {
    if(!f)return false;
    for(unsigned d=0;d<GEN9_FW_COUNT;d++)
        if(f->ack[d]!=(f->ready[d]?f->request[d]:0))return false;
    return true;
}
void gen9_forcewake_init(struct gen9_forcewake *f,uint16_t scratch) {
    if(f){memset(f,0,sizeof *f);f->gt_scratch=scratch;}
}
bool gen9_forcewake_ready(struct gen9_forcewake *f,unsigned d,bool ready,bool quiet) {
    if(!valid(f) || d>=GEN9_FW_COUNT)return false;
    if(!ready && (f->request[d] || !quiet))return false;
    f->ready[d]=ready;
    f->ack[d]=ready?f->request[d]:0;
    return true;
}
bool gen9_forcewake_access(struct gen9_forcewake *f,uint64_t o,unsigned n,bool w,uint32_t *v) {
    static const uint32_t requests[]={0xa278,0xa188,0xa270};
    static const uint32_t acknowledgements[]={0xd84,0x130044,0xd88};
    if(!valid(f) || !v || n!=4 || (o&3))return false;
    uintptr_t p=(uintptr_t)v,q=(uintptr_t)f;
    if(p<=q?q-p<sizeof *v:p-q<sizeof *f)return false;
    for(unsigned d=0;d<GEN9_FW_COUNT;d++) {
        if(w && o==requests[d]) {
            uint16_t mask=(uint16_t)(*v>>16);
            f->request[d]=(uint16_t)((f->request[d]&~mask)|((uint16_t)*v&mask));
            f->ack[d]=f->ready[d]?f->request[d]:0;
            return true;
        }
        if(!w && o==acknowledgements[d]) {
            *v=f->ack[d];
            if(d==GEN9_FW_GT)*v|=(uint32_t)f->gt_scratch<<16;
            return true;
        }
    }
    return false;
}
