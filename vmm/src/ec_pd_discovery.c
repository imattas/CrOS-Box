#include "ec_pd_discovery.h"
#include <string.h>
void ec_pd_discovery_init(struct ec_pd_discovery *p){memset(p,0,sizeof *p);}
bool ec_pd_discovery_command(void *ctx,uint16_t cmd,uint8_t version,const uint8_t *params,size_t n,struct ec_packet_reply *reply){
    const struct ec_pd_discovery *p=ctx;
    if(!p||!reply||cmd!=0x113||(!params&&n)||n>EC_PACKET_DATA_MAX)return false;
    struct ec_packet_reply out=*reply;out.result=0;out.size=0;
    if(version)out.result=6;
    else{
        if(n<1)return false;
        unsigned port=params[0];
        if(port>=2)out.result=3;
        else{
            uint32_t header=p->identity[port][0],product=p->identity[port][2];
            out.data[0]=(uint8_t)header;out.data[1]=(uint8_t)(header>>8);
            out.data[4]=(uint8_t)((header>>27)&7);
            if(header&0xffff){out.data[2]=(uint8_t)(product>>16);out.data[3]=(uint8_t)(product>>24);}
            out.size=5;
        }
    }
    *reply=out;return true;
}
