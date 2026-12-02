#ifndef CROS_BOX_INTEL_IDMA_BLOCK_H
#define CROS_BOX_INTEL_IDMA_BLOCK_H
#include <stdbool.h>
#include <stdint.h>

enum intel_idma_io { INTEL_IDMA_IO_OK, INTEL_IDMA_IO_WAIT, INTEL_IDMA_IO_FAULT };
enum intel_idma_block_state {
    INTEL_IDMA_BLOCK_IDLE, INTEL_IDMA_BLOCK_ACTIVE, INTEL_IDMA_BLOCK_WAIT,
    INTEL_IDMA_BLOCK_DONE, INTEL_IDMA_BLOCK_FAULT
};
/* Callbacks perform one synchronous little-endian beat, never a host pointer
 * cast. WAIT/FAULT must have no side effects; reads must not consume FIFO data
 * unless returning OK. Memory callbacks must check their own mapped bounds. */
typedef enum intel_idma_io (*intel_idma_read)(void *, bool, uint64_t, unsigned, uint32_t *);
typedef enum intel_idma_io (*intel_idma_write)(void *, bool, uint64_t, unsigned, uint32_t);
struct intel_idma_block {
    intel_idma_read read;
    intel_idma_write write;
    void *context;
    uint64_t source, destination;
    uint32_t length, read_bytes, written_bytes;
    unsigned source_width, destination_width, buffered;
    bool source_peripheral, destination_peripheral;
    uint8_t buffer[4];
    enum intel_idma_block_state state;
};
void intel_idma_block_init(struct intel_idma_block *, intel_idma_read,
                           intel_idma_write, void *);
/* Internal datapath reset, not a claim about platform/PCI reset semantics.
 * Discards buffered bytes but cannot undo previously committed writes. */
void intel_idma_block_reset(struct intel_idma_block *);
/* Supports unchained, no-writeback blocks with incrementing memory and fixed
 * peripheral, 1/2/4-byte beats, single-beat bursts and no gather/scatter.
 * CTL_HI contains only a nonzero byte count. Invalid/unsupported requests leave
 * the object untouched. Descriptor fetch, channel registers and IRQs are owned
 * by the future controller; this primitive does not fabricate those effects. */
bool intel_idma_block_start(struct intel_idma_block *, uint64_t, uint64_t,
                            uint32_t ctllo, uint32_t ctlhi);
/* At most one read or write callback per step. WAIT is transient; FAULT is
 * terminal and preserves completed-byte counters and undelivered buffer data. */
enum intel_idma_block_state intel_idma_block_step(struct intel_idma_block *);
#endif
