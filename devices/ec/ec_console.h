#ifndef CROS_BOX_EC_CONSOLE_H
#define CROS_BOX_EC_CONSOLE_H
#include "ec_host_packet.h"
#define EC_CONSOLE_SIZE 1024u
/* Eve NPCX software UART ring, not the AP serial port or physical UART MMIO. */
struct ec_console {
    uint32_t snapshot_head;
    uint8_t buf[EC_CONSOLE_SIZE];
    uint32_t snapshot_tail,last_snapshot_head,head,next_snapshot_head,tail;
};
void ec_console_init(struct ec_console *);
/* -1: invalid model state; 0: queued; 1: dropped because full.
 * Newline first queues CR; a full ring can then drop LF, as in original code. */
int ec_console_putc(struct ec_console *,uint8_t);
/* Advance only bytes actually consumed by a future EC UART output backend.
 * This does not erase the retained history or claim physical transmission. */
bool ec_console_drain(struct ec_console *,size_t);
bool ec_console_command(void *,uint16_t,uint8_t,const uint8_t *,size_t,struct ec_packet_reply *);
#endif
