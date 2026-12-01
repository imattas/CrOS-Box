#include "e1000_phy_status.h"
/* Intel 317453006EN Table 13-17: copper 82540, not 82541/82547.
 * Extended capability/status, preamble suppression, autoneg ability,
 * and 10/100 full/half capability bits. No negotiated state is implied. */
#define CAPABILITIES 0x7949u
bool e1000_phy_status_init(struct e1000_phy_status *p) {
    if(!p)return false;
    *p=(struct e1000_phy_status){.initialized=true,.link_loss=true,.control=0x1140};return true;
}
bool e1000_phy_status_reset(struct e1000_phy_status *p) {
    if(!p || !p->initialized)return false;
    return e1000_phy_status_init(p);
}
bool e1000_phy_status_observe(struct e1000_phy_status *p,bool link,bool complete,bool jabber,bool fault) {
    if(!p || !p->initialized)return false;
    if(!link)p->link_loss=true;
    p->jabber_latch|=jabber;p->fault_latch|=fault;
    p->link_up=link;p->autoneg_complete=complete;p->jabber=jabber;p->remote_fault=fault;
    return true;
}
enum e1000_mdi_result e1000_phy_status_transfer(void *ctx,const struct e1000_mdi_request *r,uint16_t *out) {
    struct e1000_phy_status *p=ctx;
    if(!p || !p->initialized || !r || !out || r->phy!=1)
        return E1000_MDI_UNSUPPORTED;
    if(r->reg==0) {
        if(r->write) {p->control=(uint16_t)(r->data&0x7fff);return E1000_MDI_DONE;}
        *out=p->control;return E1000_MDI_DONE;
    }
    if(r->write)return E1000_MDI_UNSUPPORTED;
    /* PHY-ID and vendor registers are not established for this profile.
     * Return a real MDIC read error so the guest sees completion with ERROR;
     * never invent an identifier value. */
    if(r->reg==2 || r->reg==3)return E1000_MDI_READ_ERROR;
    if(r->reg!=1)return E1000_MDI_UNSUPPORTED;
    *out=(uint16_t)(CAPABILITIES|(p->autoneg_complete?0x20:0)|
        ((p->link_up && !p->link_loss)?4:0)|
        ((p->jabber || p->jabber_latch)?2:0)|((p->remote_fault || p->fault_latch)?0x10:0));
    p->link_loss=!p->link_up;p->jabber_latch=false;p->fault_latch=false;
    return E1000_MDI_DONE;
}
