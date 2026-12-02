#ifndef CROS_E1000_PHY_STATUS_H
#define CROS_E1000_PHY_STATUS_H
#include "e1000_mdic.h"
/* 82540 copper PHY status slice, not a complete PHY or a negotiator.
 * Owner supplies observed conditions; no automatic link/autoneg success.
 * Calls serialized; MDI reads consume latches only when transfer is serviced. */
struct e1000_phy_status {
    bool initialized,link_up,autoneg_complete,jabber,remote_fault;
    bool link_loss,jabber_latch,fault_latch;
    uint16_t control,advertisement,partner_ability,gig_control;
    uint16_t spec_control,ext_spec_control;
};
bool e1000_phy_status_init(struct e1000_phy_status *);
/* Reset of this status slice only, not completion of a PHY reset command. */
bool e1000_phy_status_reset(struct e1000_phy_status *);
bool e1000_phy_status_observe(struct e1000_phy_status *,bool link_up,
                            bool autoneg_complete,bool jabber,bool remote_fault);
enum e1000_mdi_result e1000_phy_status_transfer(void *,const struct e1000_mdi_request *,uint16_t *);
#endif
