#ifndef CROS_BOX_EC_PANIC_H
#define CROS_BOX_EC_PANIC_H
#include "ec_host_packet.h"
/* Original Eve Cortex-M record at 0x200c778c, 116 bytes. Retained for the
 * device lifetime, not a flash object. No panic producer or EC reset modeled. */
struct ec_panic { uint8_t record[116]; };
/* Cold virtual device creation only; never clear on a host reset/sysjump. */
void ec_panic_init(struct ec_panic *);
bool ec_panic_command(void *,uint16_t,uint8_t,const uint8_t *,size_t,struct ec_packet_reply *);
#endif
