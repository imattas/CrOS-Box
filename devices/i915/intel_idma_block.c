#include "intel_idma_block.h"
#include <string.h>

void intel_idma_block_init(struct intel_idma_block *d, intel_idma_read read,
                           intel_idma_write write, void *context) {
    memset(d, 0, sizeof *d);
    d->read = read; d->write = write; d->context = context;
}
void intel_idma_block_reset(struct intel_idma_block *d) {
    intel_idma_block_init(d, d->read, d->write, d->context);
}
bool intel_idma_block_start(struct intel_idma_block *d, uint64_t source,
                            uint64_t destination, uint32_t low, uint32_t high) {
    const uint32_t allowed = (3u << 20) | (1u << 10) | (1u << 8) |
                             (7u << 4) | (7u << 1) | 1;
    unsigned direction = (low >> 20) & 3;
    unsigned sw = (low >> 4) & 7, dw = (low >> 1) & 7;
    if (d->state == INTEL_IDMA_BLOCK_ACTIVE || !d->read || !d->write ||
        (low & ~allowed) || !high || high > 0x1ffff || sw > 2 || dw > 2 ||
        (direction != 1 && direction != 2)) return false;
    if ((low & ((1u << 10) | (1u << 8))) !=
        (direction == 1 ? 1u << 8 : 1u << 10)) return false;
    sw = 1u << sw; dw = 1u << dw;
    if (source % sw || destination % dw || high % sw || high % dw) return false;
    uint64_t source_span = direction == 1 ? high : sw;
    uint64_t destination_span = direction == 2 ? high : dw;
    if (source > UINT64_MAX - (source_span - 1) ||
        destination > UINT64_MAX - (destination_span - 1)) return false;
    intel_idma_block_reset(d);
    d->source = source; d->destination = destination;
    d->source_width = sw; d->destination_width = dw;
    d->source_peripheral = direction == 2;
    d->destination_peripheral = direction == 1;
    d->length = high;
    d->state = INTEL_IDMA_BLOCK_ACTIVE;
    return true;
}
enum intel_idma_block_state intel_idma_block_step(struct intel_idma_block *d) {
    if (d->state != INTEL_IDMA_BLOCK_ACTIVE) return d->state;
    enum intel_idma_io result;
    if (d->buffered >= d->destination_width) {
        uint32_t value = 0;
        for (unsigned i = 0; i < d->destination_width; ++i)
            value |= (uint32_t)d->buffer[i] << (8 * i);
        uint64_t address = d->destination +
            (d->destination_peripheral ? 0 : d->written_bytes);
        result = d->write(d->context, d->destination_peripheral, address,
                          d->destination_width, value);
        if (result == INTEL_IDMA_IO_OK) {
            d->written_bytes += d->destination_width;
            d->buffered -= d->destination_width;
            memmove(d->buffer, d->buffer + d->destination_width, d->buffered);
            if (d->written_bytes == d->length) d->state = INTEL_IDMA_BLOCK_DONE;
        }
    } else {
        uint32_t value = 0;
        uint64_t address = d->source + (d->source_peripheral ? 0 : d->read_bytes);
        result = d->read(d->context, d->source_peripheral, address,
                         d->source_width, &value);
        if (result == INTEL_IDMA_IO_OK) {
            for (unsigned i = 0; i < d->source_width; ++i)
                d->buffer[d->buffered++] = (uint8_t)(value >> (8 * i));
            d->read_bytes += d->source_width;
        }
    }
    if (result == INTEL_IDMA_IO_WAIT) return INTEL_IDMA_BLOCK_WAIT;
    if (result != INTEL_IDMA_IO_OK) d->state = INTEL_IDMA_BLOCK_FAULT;
    return d->state;
}
