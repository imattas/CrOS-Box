#include "amd_clock_mailbox.h"
/* f1167629f209 rv1_clk_mgr_vbios_smu.c and mp_9_0_offset.h:
 * MP1 segment0 0x16000 dwords plus C2PMSG 67/83/91 offsets. */
#define MESSAGE  0x58a0cu
#define PARAMETER 0x58a4cu
#define RESPONSE 0x58a6cu
bool amd_clock_mailbox_init(struct amd_clock_mailbox *m,void *ctx,
    bool (*apply)(void *,uint32_t,uint32_t,uint32_t *)) {
    if(!m)return false;
    *m=(struct amd_clock_mailbox){0};m->context=ctx;m->apply=apply;return true;
}
bool amd_clock_mailbox_read(void *ctx,uint32_t a,uint32_t *out) {
    struct amd_clock_mailbox *m=ctx;
    if(!m || !out)return false;
    if(a==PARAMETER && m->parameter_known){*out=m->parameter;return true;}
    if(a==RESPONSE && m->response_known){*out=m->response;return true;}
    return false;
}
bool amd_clock_mailbox_write(void *ctx,uint32_t a,uint32_t v) {
    struct amd_clock_mailbox *m=ctx;
    if(!m)return false;
    if(a==RESPONSE) {
        if(v)return false;
        m->response=0;m->response_known=true;m->parameter_written=false;return true;
    }
    if(a==PARAMETER) {
        m->parameter=v;m->parameter_known=true;m->parameter_written=true;return true;
    }
    if(a==MESSAGE) {
        if((v!=4 && v!=5) || !m->response_known || m->response!=0 ||
           !m->parameter_known || !m->parameter_written || !m->apply)return false;
        uint32_t actual;
        if(!m->apply(m->context,v,m->parameter,&actual))return false;
        m->parameter=actual;m->response=1;m->parameter_written=false;return true;
    }
    return false;
}
