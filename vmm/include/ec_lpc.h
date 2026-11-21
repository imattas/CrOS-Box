#ifndef CROS_BOX_EC_LPC_H
#define CROS_BOX_EC_LPC_H
#include "ec_host_packet.h"
#include "ec_events.h"
#include "ec_motion.h"
struct ec_lpc {
    uint8_t packet[256], request[256], status, result;
    unsigned phase;
    const struct ec_events *events; /* Borrowed event-state view, optional. */
    const struct ec_motion *motion; /* Same status byte used by DUMP, optional. */
    ec_packet_dispatch dispatch;
    void *context;
};
/* Cold virtual-device initialization, not a physical EC reboot/sysjump. */
void ec_lpc_init(struct ec_lpc *, ec_packet_dispatch, void *);
bool ec_lpc_read(struct ec_lpc *, uint16_t port, uint8_t *);
bool ec_lpc_write(struct ec_lpc *, uint16_t port, uint8_t);
/* Called by scheduler independently of guest polls. False leaves pending work
 * uncompleted and must stop the probe, never be turned into a success reply. */
bool ec_lpc_step(struct ec_lpc *);
#endif
