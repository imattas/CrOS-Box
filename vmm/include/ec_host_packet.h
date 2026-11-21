#ifndef CROS_BOX_EC_HOST_PACKET_H
#define CROS_BOX_EC_HOST_PACKET_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define EC_PACKET_MAX 256u
#define EC_PACKET_DATA_MAX 248u
struct ec_packet_reply {
    uint16_t result;
    size_t size;
    uint8_t data[EC_PACKET_DATA_MAX];
};
/* False means unimplemented, NOT EC_RES_INVALID_COMMAND. The backend must
 * reject unsupported work before mutating its device state. */
typedef bool (*ec_packet_dispatch)(void *, uint16_t, uint8_t,
                                  const uint8_t *, size_t, struct ec_packet_reply *);
/* Protocol-3 framing only. No LPC registers, firmware execution or commands.
 * Request/response may overlap. written must not alias either buffer.
 * False leaves response and written unchanged; malformed guest packets instead
 * produce the documented error response when a valid output buffer is supplied.
 * The callback receives at most 248 bytes and owns its bounded reply structure.
 */
bool ec_host_packet(const uint8_t *request, size_t request_size,
                    uint8_t *response, size_t capacity, size_t *written,
                    ec_packet_dispatch dispatch, void *context);
/* Shared-memory variant: response[0..capacity) must be initialized device
 * memory. Seed callback data from its existing payload bytes; retain bytes the
 * callback does not overwrite within its declared reply. All other framing,
 * overlap and failure-atomicity rules above still apply. */
bool ec_host_packet_preserve(const uint8_t *,size_t,uint8_t *,size_t,size_t *,
                             ec_packet_dispatch,void *);
#endif
