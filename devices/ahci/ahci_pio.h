#ifndef CROS_BOX_AHCI_PIO_H
#define CROS_BOX_AHCI_PIO_H
#include "ahci_receive.h"
#include "ahci_prdt.h"
/* Direct-attached, nonqueued PIO substate, AHCI 1.3.1 5.3.9/5.3.10/5.3.11.
 * Owner has running command/receive engines and a validated active PIO-input
 * command (including matching header direction), stable buffers and an immutable PRDT
 * for that command. Configuration cannot change while active.
 * Setup and data originate from the separately modeled device; no IDENTIFY
 * content, link negotiation, CRC engine or synthetic device readiness here.
 * Supported: one complete, even-sized data FIS (1..8192 bytes) per setup,
 * non-error status. Output blocks require busy E_Status until separate D2H
 * completion. Unsupported lengths/errors stop explicitly. This is
 * not a complete PIO transport. Owner handles the remaining hardware error paths.
 * Setup publishes PSFIS and initial TFD but does not retire the command.
 * Data must be link-validated, in host storage disjoint from guest RAM. After
 * each successful call, owner synchronizes interrupt tiers before guest access.
 * Reset/engine stop must invalidate via ahci_receive_invalidate before reuse. */
enum ahci_receive_result ahci_pio_setup(struct ahci_receive *,struct guest_memory *,
    uint64_t generation,bool receive_enabled,const uint8_t *fis,size_t length);
enum ahci_receive_result ahci_pio_data(struct ahci_receive *,struct guest_memory *,
    uint64_t generation,const struct ahci_prdt *,const uint8_t *data,size_t length);
/* Command-scoped cursor: zero-init once, retain immutable PRDT and stable RAM,
 * receiver/base bindings until command completion/reset. O(PRDs + bytes) across
 * all blocks. Host-only fields must not be modified by the caller after init. */
struct ahci_pio_stream {
    struct ahci_receive *receiver;
    struct guest_memory *memory;
    const struct ahci_prdt *plan;
    uint64_t generation,clb,fb;
    unsigned index;
    uint32_t offset,transferred;
};
bool ahci_pio_stream_init(struct ahci_pio_stream *,struct ahci_receive *,struct guest_memory *,
    uint64_t generation,const struct ahci_prdt *);
enum ahci_receive_result ahci_pio_stream_data(struct ahci_pio_stream *,const uint8_t *,size_t);
/* Gather guest payload into writable host storage after an output setup.
 * Caller establishes successful link delivery before accepting this transition;
 * does not imply backend media commit or final command completion. */
enum ahci_receive_result ahci_pio_stream_read(struct ahci_pio_stream *,uint8_t *,size_t);
#endif
