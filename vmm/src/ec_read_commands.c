#include "ec_read_commands.h"
#include <string.h>
static uint32_t read32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void write32(uint8_t *p, uint32_t value) {
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(value >> (8 * i));
}
bool ec_read_commands(void *context, uint16_t command, uint8_t version,
                      const uint8_t *params, size_t size, struct ec_packet_reply *reply) {
    const struct ec_read_backend *backend = context;
    if (!backend || !backend->read || !reply || (!params && size) || size > EC_PACKET_DATA_MAX)
        return false;
    if (command != 1 && command != 11 && command != 17)
        return false;
    struct ec_packet_reply next = {0};
    if (version) {
        next.result = 6; /* EC_RES_INVALID_VERSION: only version 0 is registered. */
    } else if (command == 1) {
        if (size < 4) return false; /* Original handler assumes a full parameter block. */
        write32(next.data, read32(params) + UINT32_C(0x01020304));
        next.size = 4;
    } else if (command == 11) {
        write32(next.data, 1u << 3);
        next.data[5] = 1; /* 256-byte request packet, little endian. */
        next.data[7] = 1; /* 256-byte response packet. Flags remain zero. */
        next.size = 12;
    } else {
        if (size < 8) return false;
        uint32_t offset = read32(params), length = read32(params + 4);
        if (length > EC_PACKET_DATA_MAX) {
            next.result = 11; /* EC_RES_OVERFLOW, checked before backing range. */
        } else if (offset > EVE_EC_FLASH_SIZE || length > EVE_EC_FLASH_SIZE - offset ||
                   !backend->read(backend->context, offset, next.data, length)) {
            next.result = 2; /* EC_RES_ERROR from a failed flash read. */
        } else {
            next.size = length;
        }
    }
    *reply = next;
    return true;
}
