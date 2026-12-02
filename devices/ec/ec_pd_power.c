#include "ec_pd_power.h"
#include <string.h>
static void put16(uint8_t *p,unsigned n){p[0]=(uint8_t)n;p[1]=(uint8_t)(n>>8);}
void ec_pd_power_init(struct ec_pd_power *p){
    memset(p,0,sizeof *p);p->selected_port=p->selected_supplier=-1;
    for(unsigned s=0;s<9;s++)for(unsigned port=0;port<2;port++)
        p->supplier[s][port].current=p->supplier[s][port].voltage=-1;
    for(unsigned port=0;port<2;port++)p->port[port].rp=1;
}
bool ec_pd_power_command(void *ctx,uint16_t cmd,uint8_t version,const uint8_t *params,size_t n,struct ec_packet_reply *reply){
    const struct ec_pd_power *p=ctx;
    if(!p||!reply||cmd!=0x103||(!params&&n)||n>EC_PACKET_DATA_MAX)return false;
    struct ec_packet_reply out=*reply;out.result=0;out.size=0;
    if(version){out.result=6;*reply=out;return true;}
    if(n<1)return false;
    /* Do not emulate the original invalid-port assertion / out-of-range RAM
     * accesses or invent charger/ramp/ADC readings for an active supplier. */
    int port=params[0]==255?p->selected_port:params[0];
    if(port<0||port>=2||p->selected_port!=-1||p->selected_supplier!=-1||
       p->port[port].rp>2||p->port[port].capability>2)return false;
    for(unsigned s=0;s<9;s++)
        if(p->supplier[s][port].current>0&&p->supplier[s][port].voltage>0)return false;
    bool source=p->port[port].connected&&p->port[port].source;
    out.data[0]=source?1:0;out.data[1]=0;out.data[2]=p->port[port].capability==1;
    put16(out.data+4,0);put16(out.data+6,source?5000:0);
    unsigned rp=p->port[port].rp;
    put16(out.data+8,rp==1?1500:rp==2?3000:500);
    /* Original no-supplier path does not write reserved1 or current_lim. */
    memset(out.data+12,0,4);out.size=16;*reply=out;return true;
}
