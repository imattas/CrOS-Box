#include "intel_idma_irq.h"
#include <string.h>

static uint32_t summary(const struct intel_idma_irq *d) {
    uint32_t value = 0;
    for (unsigned i = 0; i < 5; ++i)
        if (d->raw[i] & d->mask[i]) value |= 1u << i;
    return value;
}
static void update(struct intel_idma_irq *d) {
    bool level = summary(d) != 0;
    if (level == d->level) return;
    d->level = level;
    if (d->irq) d->irq(d->context, level);
}
void intel_idma_irq_init(struct intel_idma_irq *d,
                         void (*irq)(void *, bool), void *context) {
    memset(d, 0, sizeof *d);
    d->irq = irq;
    d->context = context;
}
void intel_idma_irq_reset(struct intel_idma_irq *d) {
    memset(d->raw, 0, sizeof d->raw);
    memset(d->mask, 0, sizeof d->mask);
    update(d);
}
bool intel_idma_irq_latch(struct intel_idma_irq *d, unsigned kind, unsigned ch) {
    if (kind >= 5 || ch >= 2) return false;
    d->raw[kind] |= (uint8_t)(1u << ch);
    update(d);
    return true;
}
static bool index_at(unsigned offset, unsigned base, unsigned *index) {
    if (offset < base || offset > base + 32 || (offset - base) % 8) return false;
    *index = (offset - base) / 8;
    return true;
}
bool intel_idma_irq_read(const struct intel_idma_irq *d, unsigned off,
                        unsigned width, uint32_t *value) {
    unsigned i;
    if (width != 4 || !value) return false;
    if (index_at(off, 0x2c0, &i)) *value = d->raw[i];
    else if (index_at(off, 0x2e8, &i)) *value = d->raw[i] & d->mask[i];
    else if (index_at(off, 0x310, &i)) *value = d->mask[i];
    else if (off == 0x360) *value = summary(d);
    else return false;
    return true;
}
bool intel_idma_irq_write(struct intel_idma_irq *d, unsigned off,
                         unsigned width, uint32_t value) {
    unsigned i;
    if (width != 4) return false;
    if (index_at(off, 0x310, &i)) {
        if (value & ~0x303u) return false;
        uint32_t enable = (value >> 8) & 3;
        d->mask[i] = (uint8_t)((d->mask[i] & ~enable) | (value & enable));
    } else if (index_at(off, 0x338, &i)) {
        if (value & ~3u) return false;
        d->raw[i] &= (uint8_t)~value;
    } else return false;
    update(d);
    return true;
}
