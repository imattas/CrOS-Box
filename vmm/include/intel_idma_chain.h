#ifndef CROS_BOX_INTEL_IDMA_CHAIN_H
#define CROS_BOX_INTEL_IDMA_CHAIN_H
#include "intel_idma_block.h"
enum intel_idma_chain_state {
    INTEL_IDMA_CHAIN_IDLE, INTEL_IDMA_CHAIN_FETCH, INTEL_IDMA_CHAIN_TRANSFER,
    INTEL_IDMA_CHAIN_WAIT, INTEL_IDMA_CHAIN_DONE, INTEL_IDMA_CHAIN_FAULT,
    INTEL_IDMA_CHAIN_UNSUPPORTED
};
/* No-status-writeback path: fetch SAR/DAR/LLP/CTL, not SSTAT/DSTAT.
 * This is an execution primitive, not PCI/channel registers or IRQ delivery.
 * CTL words remain available to a future controller for event qualification. */
struct intel_idma_chain {
    struct intel_idma_block block;
    uint64_t descriptor, next;
    uint32_t words[8];
    unsigned fetched;
    enum intel_idma_chain_state state;
};
void intel_idma_chain_init(struct intel_idma_chain *, intel_idma_read,
                           intel_idma_write, void *);
void intel_idma_chain_reset(struct intel_idma_chain *);
bool intel_idma_chain_start(struct intel_idma_chain *, uint64_t);
/* At most one 32-bit descriptor read OR one data beat per call. A WAIT retains
 * fetch/transfer progress. Fault/unsupported is terminal until explicit restart.
 * Reset discards staging, but does not undo earlier blocks or endpoint effects. */
enum intel_idma_chain_state intel_idma_chain_step(struct intel_idma_chain *);
#endif
