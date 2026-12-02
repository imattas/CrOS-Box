#ifndef CROS_BOX_INTEL_IDMA_IRQ_H
#define CROS_BOX_INTEL_IDMA_IRQ_H
#include <stdbool.h>
#include <stdint.h>

/* Two-channel IDMA interrupt bank; offsets relative to IDMA, not PCI BAR0.
 * Event classes: transfer, block, source transaction, destination, error.
 * This does not execute DMA or qualify descriptor interrupt-enable state.
 * The DMA engine must latch only events it actually generated. */
struct intel_idma_irq {
    uint8_t raw[5], mask[5];
    bool level;
    void (*irq)(void *, bool);
    void *context;
};
/* Init is for a new object. Use reset to deassert an existing output. */
void intel_idma_irq_init(struct intel_idma_irq *, void (*)(void *, bool), void *);
void intel_idma_irq_reset(struct intel_idma_irq *);
bool intel_idma_irq_latch(struct intel_idma_irq *, unsigned kind, unsigned channel);
/* Only documented 32-bit low-register accesses are supported. Unknown offsets,
 * widths, reserved write bits and wrong-direction accesses fail atomically. */
bool intel_idma_irq_read(const struct intel_idma_irq *, unsigned, unsigned, uint32_t *);
bool intel_idma_irq_write(struct intel_idma_irq *, unsigned, unsigned, uint32_t);
#endif
