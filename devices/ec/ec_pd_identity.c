#include "ec_pd_identity.h"
#include <string.h>
void ec_pd_identity_init(struct ec_pd_identity *e){memset(e,0,sizeof *e);}
bool ec_pd_identity_store(struct ec_pd_identity *e,unsigned port,uint16_t id,const uint8_t *hash,uint8_t image){
    if(!e||port>=2||!hash)return false;
    e->port[port].device_id=id;memcpy(e->port[port].hash,hash,20);e->port[port].image=image;
    return true;
}
bool ec_pd_identity_forget(struct ec_pd_identity *e,unsigned port){
    if(!e||port>=2)return false;
    e->port[port].device_id=0;return true;
}
bool ec_pd_identity_command(void *context,uint16_t command,uint8_t version,const uint8_t *p,size_t n,struct ec_packet_reply *reply){
    struct ec_pd_identity *e=context;
    if(!e||!reply||command!=0x112||(!p&&n)||n>EC_PACKET_DATA_MAX)return false;
    struct ec_packet_reply next=*reply;next.result=0;next.size=0;
    if(version)next.result=6;
    else {
        if(n<1)return false;
        unsigned port=p[0];
        if(port>=2)next.result=3;
        else {
            uint16_t id=e->port[port].device_id;
            next.data[0]=(uint8_t)id;next.data[1]=(uint8_t)(id>>8);
            if(id)memcpy(next.data+2,e->port[port].hash,20);
            /* Original packed ABI is 27 bytes, reserved byte 22 untouched.
             * Original short-enum storage is widened into LE32 at offset 23. */
            next.data[23]=e->port[port].image;
            next.data[24]=next.data[25]=next.data[26]=0;next.size=27;
        }
    }
    *reply=next;return true;
}
