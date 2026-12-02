#ifndef CROS_BOX_EC_PD_POWER_H
#define CROS_BOX_EC_PD_POWER_H
#include "ec_host_packet.h"
/* Eve charge-manager query state. No electrical PD/TCPC or charger execution. */
struct ec_pd_power {
    int selected_port,selected_supplier;
    /* Maximum of RO (8) and RW (9); no active supplier is handled yet. */
    struct { int32_t current,voltage; } supplier[9][2];
    struct { uint8_t rp,capability; bool connected,source; } port[2];
};
/* New virtual EC: no selected source, suppliers uninitialized, ports detached,
 * source Rp initialized to the pinned CONFIG_USB_PD_PULLUP (1.5 A). */
void ec_pd_power_init(struct ec_pd_power *);
/* Caller provides retained LPC reply bytes. Active suppliers/charging and
 * invalid ports/state remain explicit unsupported operations. */
bool ec_pd_power_command(void *,uint16_t,uint8_t,const uint8_t *,size_t,struct ec_packet_reply *);
#endif
