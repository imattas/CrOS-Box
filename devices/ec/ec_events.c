#include "ec_events.h"
#include <string.h>
void ec_events_init(struct ec_events *e) { memset(e,0,sizeof *e); }
static bool quiet(const struct ec_events *e) {
    return !(e->pending & (e->mask[0]|e->mask[1]|e->mask[2]));
}
bool ec_events_set_pending(struct ec_events *e,uint32_t pending) {
    if(!e)return false;
    struct ec_events next=*e;next.pending=pending;
    if(!quiet(&next))return false;
    *e=next;return true;
}
static int mask_index(uint16_t command,bool *write) {
    *write=false;
    switch(command) {
    case 0x88:return 0;case 0x89:return 1;case 0x8d:return 2;
    case 0x8a:*write=true;return 0;case 0x8b:*write=true;return 1;case 0x8e:*write=true;return 2;
    default:return -1;
    }
}
bool ec_event_command_known(uint16_t command) {bool write;return command==0x67||mask_index(command,&write)>=0;}
bool ec_event_commands(void *context,uint16_t command,uint8_t version,const uint8_t *params,size_t size,struct ec_packet_reply *reply) {
    struct ec_events *e=context;bool write;int index=mask_index(command,&write);
    if(!e||!reply||(index<0&&command!=0x67)||(!params&&size)||size>EC_PACKET_DATA_MAX)return false;
    struct ec_packet_reply result={0};
    if(version)result.result=6;
    else if(command==0x67) {
        /* Original empty scan returns UNAVAILABLE. With Eve's
         * CONFIG_MKBP_USE_HOST_EVENT, set_host_interrupt(0) has no side effect.
         * Never discard pending sources or invent their event payloads. */
        if(e->mkbp_pending)return false;
        result.result=9;
    } else if(write) {
        if(size<4)return false;
        struct ec_events next=*e;
        next.mask[index]=params[0]|(uint32_t)params[1]<<8|(uint32_t)params[2]<<16|(uint32_t)params[3]<<24;
        /* Original setter calls update_host_event_status. Until its external
         * outputs are implemented, do not acknowledge work requiring them. */
        if(!quiet(&next))return false;
        *e=next;
    } else {
        for(unsigned i=0;i<4;i++)result.data[i]=(uint8_t)(e->mask[index]>>(8*i));
        result.size=4;
    }
    *reply=result;return true;
}
