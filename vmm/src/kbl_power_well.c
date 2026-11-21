#include "kbl_power_well.h"
#include <string.h>
static const unsigned shifts[]={0,2,4,6,8,28,30};
static uint8_t wanted(const struct kbl_power_well *p) {
    return p->request[0]|p->request[1]|p->external;
}
static bool valid(const struct kbl_power_well *p) {
    if(!p || ((p->request[0]|p->request[1]|p->external|p->state)&128) ||
       (p->fuse_pg1 && (!p->fuse_pg0 || !(p->state&(1u<<KBL_PW1)))))return false;
    unsigned d=wanted(p),s=p->state;
    if(((d|s)&(1u<<KBL_PW1)) && !p->fuse_pg0)return false;
    if(((d|s)&(1u<<KBL_PW2)) &&
       (!p->fuse_pg1 || !(s&(1u<<KBL_PW1)) || !(d&(1u<<KBL_PW1))))return false;
    return true;
}
static bool change(struct kbl_power_well *p,unsigned owner,uint8_t v) {
    if(!valid(p) || v&128)return false;
    uint8_t old=owner<2?p->request[owner]:p->external;
    if((old^v)&(wanted(p)^p->state))return false;
    struct kbl_power_well next=*p;
    if(owner<2)next.request[owner]=v;else next.external=v;
    if(!valid(&next))return false;
    *p=next;return true;
}
void kbl_power_well_init(struct kbl_power_well *p) { if(p)memset(p,0,sizeof *p); }
bool kbl_power_well_fuses(struct kbl_power_well *p,bool a,bool b) {
    if(!valid(p) || (p->fuse_pg0 && !a) || (p->fuse_pg1 && !b) ||
       (b && (!a || !(p->state&(1u<<KBL_PW1)))))return false;
    p->fuse_pg0=a;p->fuse_pg1=b;return true;
}
bool kbl_power_well_external(struct kbl_power_well *p,uint8_t v) { return change(p,2,v); }
bool kbl_power_well_access(struct kbl_power_well *p,uint64_t a,unsigned n,bool w,uint32_t *v) {
    if(!valid(p) || !v || n!=4 || (a!=0x45400 && a!=0x45404))return false;
    uintptr_t x=(uintptr_t)p,y=(uintptr_t)v;
    if(x<=y?y-x<sizeof *p:x-y<sizeof *v)return false;
    unsigned owner=(unsigned)((a-0x45400)/4);
    if(w) {
        if(*v&~UINT32_C(0xf00003ff))return false;
        uint8_t request=0;
        for(unsigned i=0;i<7;i++)request|=((*v>>(shifts[i]+1))&1u)<<i;
        return change(p,owner,request);
    }
    uint32_t value=0;
    for(unsigned i=0;i<7;i++) {
        value|=((p->request[owner]>>i)&1u)<<(shifts[i]+1);
        value|=((p->state>>i)&1u)<<shifts[i];
    }
    *v=value;return true;
}
bool kbl_power_well_complete(struct kbl_power_well *p,unsigned w,bool e) {
    if(!valid(p) || w>=7)return false;
    unsigned bit=1u<<w;
    if(!(bit&(wanted(p)^p->state)) || !!(wanted(p)&bit)!=e)return false;
    struct kbl_power_well next=*p;
    next.state=e?(next.state|bit):(next.state&~bit);
    /* This is an owner-readiness token, not a FUSE_STATUS register: a report
     * from the preceding powered epoch cannot authorize a later enable. */
    if(w==KBL_PW1 && !e)next.fuse_pg1=false;
    if(!valid(&next))return false;
    *p=next;return true;
}
bool kbl_power_well_flr(struct kbl_power_well *p) { return valid(p); }
