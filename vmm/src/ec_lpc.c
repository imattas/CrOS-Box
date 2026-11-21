#include "ec_lpc.h"
#include <string.h>
void ec_lpc_init(struct ec_lpc *e, ec_packet_dispatch dispatch, void *context) {
    memset(e, 0, sizeof *e);
    e->dispatch = dispatch;
    e->context = context;
}
bool ec_lpc_read(struct ec_lpc *e, uint16_t port, uint8_t *out) {
    if (!e || !out) return false;
    if (port == 0x204) { *out = e->status; return true; }
    if (port == 0x200) {
        if (!(e->status & 1) || e->phase) return false;
        *out = e->result;
        e->status &= (uint8_t)~1;
        return true;
    }
    if (port >= 0x800 && port < 0x900) {
        if (e->phase) return false;
        *out = e->packet[port - 0x800];
        return true;
    }
    if (port >= 0x934 && port < 0x938 && e->events) {
        *out = (uint8_t)(e->events->pending >> (8 * (port - 0x934)));
        return true;
    }
    if (port == 0x990 && e->motion) { *out = e->motion->status; return true; }
    switch (port) {
    case 0x920: *out = 'E'; return true;
    case 0x921: *out = 'C'; return true;
    case 0x922: case 0x926: *out = 1; return true;
    case 0x927: *out = 3; return true;
    default: return false;
    }
}
bool ec_lpc_write(struct ec_lpc *e, uint16_t port, uint8_t value) {
    if (!e || e->phase || (e->status & 1)) return false;
    if (port >= 0x800 && port < 0x900) {
        e->packet[port - 0x800] = value;
        return true;
    }
    if (port != 0x204 || value != 0xda) return false;
    e->status = 0x0a; /* LAST_CMD | FROM_HOST; not processed yet. */
    e->phase = 1;
    return true;
}
bool ec_lpc_step(struct ec_lpc *e) {
    if (!e) return false;
    if (!e->phase) return true;
    if (e->phase == 1) {
        memcpy(e->request, e->packet, sizeof e->request);
        e->status = 0x0c; /* Command consumed; processing remains pending. */
        e->phase = 2;
        return true;
    }
    if (e->phase != 2) return false;
    uint8_t response[256];
    /* Original NPCX LPC shares request/response SRAM. Handler-unwritten bytes
     * retain that SRAM's content; they are not freshly zeroed host memory. */
    memcpy(response,e->packet,sizeof response);
    size_t written = 0;
    if (!ec_host_packet_preserve(e->request, sizeof e->request, response, sizeof response,
                        &written, e->dispatch, e->context) || response[3] || response[2] == 8)
        return false;
    memcpy(e->packet, response, written);
    e->result = response[2];
    e->status = 9; /* Result published: TO_HOST | LAST_CMD, no busy bits. */
    e->phase = 0;
    return true;
}
