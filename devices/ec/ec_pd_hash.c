#include "ec_pd_hash.h"
#include <string.h>
void ec_pd_hash_init(struct ec_pd_hash *h){memset(h,0,sizeof *h);}
bool ec_pd_hash_command(void *ctx,uint16_t cmd,uint8_t version,const uint8_t *params,size_t n,struct ec_packet_reply *reply){
    struct ec_pd_hash *h=ctx;
    if(!h||!reply||cmd!=0x111||(!params&&n)||n>EC_PACKET_DATA_MAX)return false;
    struct ec_packet_reply out=*reply;out.result=0;out.size=0;
    if(version)out.result=6;
    else{
        if(n<27||h->next>=4)return false;
        unsigned id=params[0]|(unsigned)params[1]<<8;
        if(!id)out.result=3;
        else{
            unsigned slot;
            for(slot=0;slot<4;slot++)if(id==(h->entry[slot][0]|(unsigned)h->entry[slot][1]<<8))break;
            if(slot==4){slot=h->next;h->next=(h->next+1)%4;}
            memcpy(h->entry[slot],params,27);
        }
    }
    *reply=out;return true;
}
