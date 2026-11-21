#ifndef CROS_BOX_EC_PD_DISCOVERY_H
#define CROS_BOX_EC_PD_DISCOVERY_H
#include "ec_host_packet.h"
/* Retained VDM identity words only; separate from accessory RW hash metadata.
 * No VDM receive, alternate-mode activation or physical connection implied. */
struct ec_pd_discovery { uint32_t identity[2][3]; };
void ec_pd_discovery_init(struct ec_pd_discovery *);
bool ec_pd_discovery_command(void *,uint16_t,uint8_t,const uint8_t *,size_t,struct ec_packet_reply *);
#endif
