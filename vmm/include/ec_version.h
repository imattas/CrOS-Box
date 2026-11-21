#ifndef CROS_BOX_EC_VERSION_H
#define CROS_BOX_EC_VERSION_H
#include "ec_host_packet.h"
/* Eve NPCX program context, not an executing CPU or verified firmware state.
 * The caller owns this initialized backing memory and the flash lifetime.
 * Loading changes only the loaded program range; other RAM bytes are retained.
 */
struct ec_version {
    const uint8_t *flash;
    size_t flash_size,loaded;
    uint32_t entry;
    unsigned image;
    uint8_t program[0x38000];
};
/* Bounded original-header RO load. False leaves all context bytes unchanged.
 * No guest reboot/sysjump command is implemented by this operation.
 */
bool ec_version_load_ro(struct ec_version *,const uint8_t *,size_t);
bool ec_version_command(void *,uint16_t,uint8_t,const uint8_t *,size_t,struct ec_packet_reply *);
#endif
