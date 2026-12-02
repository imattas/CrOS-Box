#ifndef CROS_BOX_EC_EVENTS_H
#define CROS_BOX_EC_EVENTS_H
#include "ec_host_packet.h"
/* Initialized transport scope: SMI, SCI and wake masks, plus pending events.
 * No interrupt, wake output, ACPI command channel or sysjump implementation.
 * Any transition requiring an asserted event output is rejected atomically. */
/* MKBP source bitmap is distinct from LPC host events. No producer, payload
 * queue or delivery is implemented yet: nonempty retrieval stops explicitly. */
struct ec_events { uint32_t mask[3], pending, mkbp_pending; };
/* Cold virtual-device initialization only. Never use for host warm reset. */
void ec_events_init(struct ec_events *);
bool ec_events_set_pending(struct ec_events *, uint32_t);
bool ec_event_command_known(uint16_t);
bool ec_event_commands(void *,uint16_t,uint8_t,const uint8_t *,size_t,struct ec_packet_reply *);
#endif
