#ifndef CROS_BOX_EC_PD_IDENTITY_H
#define CROS_BOX_EC_PD_IDENTITY_H
#include "ec_host_packet.h"
/* Pinned Eve accessory metadata only. No electrical PD controller, cable,
 * power negotiation, VDM receive, or physical disconnect is implemented. */
struct ec_pd_identity {
    struct { uint16_t device_id; uint8_t hash[20],image; } port[2];
};
void ec_pd_identity_init(struct ec_pd_identity *);
/* Internal metadata updates, not guest-command success or a port transition. */
bool ec_pd_identity_store(struct ec_pd_identity *,unsigned,uint16_t,const uint8_t *,uint8_t);
bool ec_pd_identity_forget(struct ec_pd_identity *,unsigned);
/* Reply data must contain the current LPC shared payload, including retained
 * bytes. The packet-preserve path supplies it; reserved/hash bytes may survive. */
bool ec_pd_identity_command(void *,uint16_t,uint8_t,const uint8_t *,size_t,struct ec_packet_reply *);
#endif
