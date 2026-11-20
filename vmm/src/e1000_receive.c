#include "e1000_receive.h"
#include <string.h>
/* Intel 317453006EN sections 9.2.2/9.3, Table 9-3, RCTL.CFIEN/CFI.
 * This stage does not own descriptor publication or receive completion. */
bool e1000_receive_prepare(const struct e1000_filter *f,
                           const struct e1000_receive_control *c,uint8_t *packet,
                           size_t length,size_t capacity,struct e1000_receive_prepared *out) {
    if(!f || !c || !packet || !out || length>capacity || length<14)return false;
    uint16_t type=(uint16_t)(((uint16_t)packet[12]<<8)|packet[13]);
    bool tagged=type==c->vlan_ethertype;
    if(tagged && length<18)return false;
    uint16_t tci=tagged?(uint16_t)(((uint16_t)packet[14]<<8)|packet[15]):0;
    bool accepted;
    if(!e1000_filter_address(f,&c->address,packet,length,&accepted))return false;
    if(accepted && tagged) {
        if(c->canonical_filter && ((tci&0x1000)!=0)!=c->canonical_value)
            accepted=false;
        if(accepted && c->vlan_filter &&
           !e1000_filter_vlan_lookup(f,tci&0xfff,&accepted))return false;
    }
    struct e1000_receive_prepared result={.passes_filters=accepted,.length=length};
    if(accepted && tagged && c->vlan_strip) {
        memmove(packet+12,packet+16,length-16);
        result.length-=4;result.vlan_present=true;result.vlan_tci=tci;
    }
    *out=result;return true;
}
