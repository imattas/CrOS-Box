#include "e1000_phy_status.h"
/* Intel 317453006EN Table 13-17: copper 82540, not 82541/82547.
 * Extended capability/status, preamble suppression, autoneg ability,
 * and 10/100 full/half capability bits. No negotiated state is implied. */
#define CAPABILITIES 0x7949u
#define PHY_ID1 0x0141u /* M88E1011_I_PHY_ID 0x01410c20, Linux e1000_hw.h. */
#define PHY_ID2 0x0c20u
bool e1000_phy_status_init(struct e1000_phy_status *p) {
    if(!p)return false;
    *p=(struct e1000_phy_status){.initialized=true,.link_loss=true,.control=0x1140,
        .advertisement=0x01e1,.partner_ability=0,.gig_control=0x0300,
        .spec_control=0,.ext_spec_control=0};return true;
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
    if(!p || !p->initialized || !r || !out)return E1000_MDI_UNSUPPORTED;
    /* IEEE 802.3 MDIO reads from an unpopulated address complete with no
     * response; the controller reports that as a sampled read error rather
     * than stopping the transaction engine. */
    if(r->phy!=1) {*out=0xffff;return E1000_MDI_READ_ERROR;}
    if(r->reg==0) {
        if(r->write) {p->control=(uint16_t)(r->data&0x7fff);return E1000_MDI_DONE;}
        *out=p->control;return E1000_MDI_DONE;
    }
    if(r->reg==2 || r->reg==3) {
        if(r->write)return E1000_MDI_UNSUPPORTED;
        *out=(r->reg==2)?PHY_ID1:PHY_ID2;return E1000_MDI_DONE;
    }
    if(r->reg==4 || r->reg==5 || r->reg==9 || r->reg==10 || r->reg==16 || r->reg==20 || r->reg==21) {
        if(r->write) {
            if(r->reg==4)p->advertisement=r->data;
            else if(r->reg==9)p->gig_control=r->data;
            else if(r->reg==16)p->spec_control=r->data;
            else if(r->reg==20)p->ext_spec_control=r->data;
            else return E1000_MDI_UNSUPPORTED;
            return E1000_MDI_DONE;
        }
        if(r->reg==4)*out=p->advertisement;
        else if(r->reg==5)*out=p->partner_ability;
        else if(r->reg==9)*out=p->gig_control;
        else if(r->reg==10 || r->reg==21)*out=0;
        else if(r->reg==16)*out=p->spec_control;
        else *out=p->ext_spec_control;
        return E1000_MDI_DONE;
    }
    if(r->reg==17) {
        if(r->write)return E1000_MDI_UNSUPPORTED;
        /* M88 specific status: no link is published without an external
         * producer; preserve a documented down/idle state. */
        *out=0;return E1000_MDI_DONE;
    }
    if(r->write)return E1000_MDI_UNSUPPORTED;
    if(r->reg!=1)return E1000_MDI_UNSUPPORTED;
    *out=(uint16_t)(CAPABILITIES|(p->autoneg_complete?0x20:0)|
        ((p->link_up && !p->link_loss)?4:0)|
        ((p->jabber || p->jabber_latch)?2:0)|((p->remote_fault || p->fault_latch)?0x10:0));
    p->link_loss=!p->link_up;p->jabber_latch=false;p->fault_latch=false;
    return E1000_MDI_DONE;
}
