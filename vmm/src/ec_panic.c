#include "ec_panic.h"
#include <string.h>
static uint32_t read32(const uint8_t *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
void ec_panic_init(struct ec_panic *p){memset(p,0,sizeof *p);}
bool ec_panic_command(void *context,uint16_t command,uint8_t version,const uint8_t *params,size_t size,struct ec_packet_reply *reply){
    struct ec_panic *p=context;
    if(!p||!reply||command!=0xd3||(!params&&size)||size>EC_PACKET_DATA_MAX)return false;
    struct ec_packet_reply next=*reply;next.result=0;next.size=0;
    if(version)next.result=6;
    else if(read32(p->record+112)==UINT32_C(0x21636e50)){
        uint32_t count=read32(p->record+108);
        /* Adjacent EC RAM / assertion behavior is outside this record model.
         * Never read host memory beyond the modeled retained region. */
        if(count>sizeof p->record)return false;
        memcpy(next.data,p->record,count);next.size=count;
        /* The response contains the pre-read flags. Repeated reads observe
         * this stored OLD_HOSTCMD transition, not a fabricated empty record. */
        p->record[2]|=4;
    }
    *reply=next;return true;
}
