#ifndef CROS_BOX_AHCI_PIO_H
#define CROS_BOX_AHCI_PIO_H
#include "ahci_receive.h"
#include "ahci_prdt.h"
/* Direct-attached, nonqueued PIO input substate, AHCI 1.3.1 5.3.9/5.3.11.
 * Owner has running command/receive engines and a validated active PIO-input
 * command (including header direction), stable buffers and an immutable PRDT
 * for that command. Configuration cannot change while active.
 * Setup and data originate from the separately modeled device; no IDENTIFY
 * content, link negotiation, CRC engine or synthetic device readiness here.
 * Supported: one complete, even-sized data FIS (1..8192 bytes) per setup,
 * non-error status. Other directions/lengths/errors stop explicitly. This is
 * not a complete PIO transport. Owner handles the remaining hardware error paths.
 * Setup publishes PSFIS and initial TFD but does not retire the command.
 * Data must be link-validated, in host storage disjoint from guest RAM. After
 * each successful call, owner synchronizes interrupt tiers before guest access.
 * Reset/engine stop must invalidate via ahci_receive_invalidate before reuse. */
enum ahci_receive_result ahci_pio_setup(struct ahci_receive *,struct guest_memory *,
    uint64_t generation,bool receive_enabled,const uint8_t *fis,size_t length);
enum ahci_receive_result ahci_pio_data(struct ahci_receive *,struct guest_memory *,
    uint64_t generation,const struct ahci_prdt *,const uint8_t *data,size_t length);
#endif
