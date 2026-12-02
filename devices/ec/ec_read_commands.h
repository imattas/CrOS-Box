#ifndef CROS_BOX_EC_READ_COMMANDS_H
#define CROS_BOX_EC_READ_COMMANDS_H
#include "ec_host_packet.h"
#include "ec_flash_protect.h"
#define EVE_EC_FLASH_SIZE 0x80000u
/* Single-threaded, read-only backing. A failed read must return false, never
 * substitute bytes. The backend is borrowed and must outlive dispatch. */
struct ec_read_backend {
    bool (*read)(void *, uint32_t, uint8_t *, size_t);
    void *context;
    struct ec_flash_protect *protect;
};
/* Read commands for the pinned original Eve RO/RW profile and 256-byte LPC packet.
 * Caller must bind the pinned image before exposing this Eve-specific profile.
 * HELLO, protocol info, original feature/PD port metadata, flash geometry/reads, bounded
 * version queries and binary-verified rejection of selected absent commands
 * (0x400b, 0x105, 0x134, 0xa9). Other unimplemented commands still stop.
 * Unknown operations and short unsafe parameter blocks return false without
 * publishing a reply. This is not a complete EC or a capability table. */
bool ec_read_commands(void *, uint16_t, uint8_t, const uint8_t *, size_t,
                      struct ec_packet_reply *);
#endif
