#ifndef CROS_BOX_EC_MOTION_H
#define CROS_BOX_EC_MOTION_H
#include "ec_host_packet.h"
/* Pinned Eve RO/RW profile: five physical descriptors plus activity sensor.
 * No sampled values, FIFO, power transitions or sensor initialization modeled. */
struct ec_motion { uint8_t status; };
void ec_motion_init(struct ec_motion *); /* Cold device state, not EC sysjump. */
/* Model the LPC-enabled motion task's presence-publication prologue only.
 * Presence denotes the module, not successful physical sensor initialization. */
void ec_motion_start(struct ec_motion *);
bool ec_motion_command(void *,uint16_t,uint8_t,const uint8_t *,size_t,
                       struct ec_packet_reply *);
#endif
