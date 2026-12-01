#ifndef AMD_SDMA_RING_H
#define AMD_SDMA_RING_H
#include "amd_sdma.h"
struct amd_sdma_ring {
    uint64_t base,bytes,rptr,wptr,writeback;
    bool writeback_enabled;
};
/* Functional ring consumer, not guest MMIO or microcode. All pointers are bytes.
 * Base is 256-byte aligned; capacity is a power of two. Uses the executor's GPU
 * memory backend, which must resolve address domains and disallow physical
 * aliases, MMIO and writes into submitted ring/writeback storage by commands.
 * Fetches an immutable snapshot before execution. Self-modifying commands and
 * concurrent producers are unsupported. rptr tracks completed packets even if
 * writeback fails; errors latch the executor's host stop. */
enum amd_sdma_status amd_sdma_ring_run(struct amd_sdma *,struct amd_sdma_ring *);
enum amd_sdma_status amd_sdma_ring_run_policy(struct amd_sdma *,struct amd_sdma_ring *,bool indirect_enabled);
#endif
