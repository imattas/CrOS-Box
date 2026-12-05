#ifndef CROS_BOX_INTEL_IDMA_H
#define CROS_BOX_INTEL_IDMA_H
#include "intel_idma_chain.h"
#include "intel_idma_irq.h"
struct intel_idma_channel {
    struct intel_idma_chain chain;
    uint32_t regs[8], cfglo, cfghi;
    uint64_t last_source, last_destination;
    bool enabled, loaded, source_seen, destination_seen;
};
struct intel_idma {
    struct intel_idma_channel channels[2];
    struct intel_idma_irq interrupts;
    bool enabled, disable_pending;
};
/* Internal IDMA device; no PCI identity, SSP routing or bus-master gate here.
 * Backends must enforce mapped RAM/endpoint bounds. Stepping is explicit and
 * does not claim hardware channel arbitration or cycle timing. A global-off
 * request remains pending/effectively enabled until active channels terminate. */
void intel_idma_init(struct intel_idma *,intel_idma_read,intel_idma_write,void *,
                     void (*irq)(void *,bool),void *irq_context);
void intel_idma_reset(struct intel_idma *);
bool intel_idma_mmio_read(struct intel_idma *,unsigned,unsigned,uint32_t *);
bool intel_idma_mmio_write(struct intel_idma *,unsigned,unsigned,uint32_t);
enum intel_idma_chain_state intel_idma_step(struct intel_idma *,unsigned);
#endif
