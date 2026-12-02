#include "intel_idma_irq.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct line { unsigned transitions; bool high; };
static void irq(void *ctx, bool high) {
    struct line *line = ctx;
    assert(line->high != high);
    line->high = high;
    ++line->transitions;
}
static uint32_t read_reg(struct intel_idma_irq *d, unsigned off) {
    uint32_t v = 0xdeadbeef;
    assert(intel_idma_irq_read(d, off, 4, &v));
    return v;
}
static void write_reg(struct intel_idma_irq *d, unsigned off, uint32_t v) {
    assert(intel_idma_irq_write(d, off, 4, v));
}
int main(void) {
    struct intel_idma_irq d;
    struct line line = {0};
    intel_idma_irq_init(&d, irq, &line);
    assert(read_reg(&d, 0x360) == 0);
    for (unsigned kind = 0; kind < 5; ++kind) {
        unsigned stride = kind * 8;
        for (unsigned raw = 0; raw < 4; ++raw) {
            for (unsigned mask = 0; mask < 4; ++mask) {
                intel_idma_irq_reset(&d);
                for (unsigned ch = 0; ch < 2; ++ch)
                    if (raw & (1u << ch))
                        assert(intel_idma_irq_latch(&d, kind, ch));
                assert(!line.high);
                assert(read_reg(&d, 0x2c0 + stride) == raw);
                write_reg(&d, 0x310 + stride, 0x300 | mask);
                assert(read_reg(&d, 0x310 + stride) == mask);
                assert(read_reg(&d, 0x2e8 + stride) == (raw & mask));
                assert(read_reg(&d, 0x360) == ((raw & mask) ? 1u << kind : 0));
                assert(line.high == !!(raw & mask));
                /* No write-enable bits: masks and pending state survive. */
                write_reg(&d, 0x310 + stride, mask ^ 3);
                assert(read_reg(&d, 0x310 + stride) == mask);
                write_reg(&d, 0x338 + stride, 0);
                assert(read_reg(&d, 0x2c0 + stride) == raw);
                /* Acknowledge channel 0 without affecting channel 1. */
                write_reg(&d, 0x338 + stride, 1);
                assert(read_reg(&d, 0x2c0 + stride) == (raw & 2));
                assert(line.high == !!(raw & mask & 2));
                write_reg(&d, 0x338 + stride, 2);
                assert(!line.high);
                /* A later event is visible again; no edge-only rearm fiction. */
                assert(intel_idma_irq_latch(&d, kind, 0));
                assert(line.high == !!(mask & 1));
            }
        }
    }
    intel_idma_irq_reset(&d);
    for (unsigned k = 0; k < 5; ++k) {
        write_reg(&d, 0x310 + k * 8, 0x303);
        assert(intel_idma_irq_latch(&d, k, 1));
    }
    assert(read_reg(&d, 0x360) == 31);
    unsigned transitions = line.transitions;
    assert(intel_idma_irq_latch(&d, 0, 1));
    assert(line.transitions == transitions); /* repeated pending event coalesces */
    write_reg(&d, 0x310, 0x200); /* mask only channel 1 */
    assert(read_reg(&d, 0x310) == 1);
    assert(read_reg(&d, 0x2c0) == 2);
    assert(read_reg(&d, 0x360) == 30);
    assert(line.high); /* other classes still pending */
    write_reg(&d, 0x310, 0x202); /* unmask retained work */
    assert(read_reg(&d, 0x360) == 31);

    struct intel_idma_irq before = d;
    uint32_t sentinel = 0xfeed;
    for (unsigned width = 0; width <= 8; ++width) {
        if (width == 4) continue;
        assert(!intel_idma_irq_read(&d, 0x2c0, width, &sentinel));
        assert(!intel_idma_irq_write(&d, 0x310, width, 0x300));
    }
    assert(!intel_idma_irq_read(&d, 0x338, 4, &sentinel));
    assert(!intel_idma_irq_read(&d, 0x2c4, 4, &sentinel));
    assert(!intel_idma_irq_read(&d, 0x2bf, 4, &sentinel));
    assert(!intel_idma_irq_read(&d, 0x364, 4, &sentinel));
    assert(!intel_idma_irq_read(&d, 0x360, 4, NULL));
    assert(!intel_idma_irq_write(&d, 0x2c0, 4, 0));
    assert(!intel_idma_irq_write(&d, 0x2e8, 4, 0));
    assert(!intel_idma_irq_write(&d, 0x360, 4, 0));
    assert(!intel_idma_irq_write(&d, 0x310, 4, 0x400));
    assert(!intel_idma_irq_write(&d, 0x338, 4, 4));
    assert(!intel_idma_irq_write(&d, 0x3a0, 4, 0x101));
    assert(!intel_idma_irq_latch(&d, 5, 0));
    assert(!intel_idma_irq_latch(&d, 0, 2));
    assert(!intel_idma_irq_latch(&d, ~0u, ~0u));
    assert(sentinel == 0xfeed);
    assert(memcmp(&before, &d, sizeof d) == 0);
    intel_idma_irq_reset(&d);
    assert(!line.high && read_reg(&d, 0x360) == 0);
    for (unsigned k = 0; k < 5; ++k) {
        assert(read_reg(&d, 0x2c0 + k * 8) == 0);
        assert(read_reg(&d, 0x310 + k * 8) == 0);
    }
    intel_idma_irq_init(&d, NULL, NULL);
    assert(intel_idma_irq_latch(&d, 0, 0));
    write_reg(&d, 0x310, 0x101);
    assert(read_reg(&d, 0x360) == 1);
    puts("Intel IDMA interrupt register tests passed");
    return 0;
}
