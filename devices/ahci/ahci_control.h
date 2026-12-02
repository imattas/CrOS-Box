#ifndef CROS_BOX_AHCI_CONTROL_H
#define CROS_BOX_AHCI_CONTROL_H
#include "ahci_command.h"
#include "ahci_receive.h"
#include "ata_device.h"
enum ahci_control_result {
    AHCI_CONTROL_ACCEPTED,AHCI_CONTROL_BUSY,AHCI_CONTROL_REJECTED,AHCI_CONTROL_UNSUPPORTED
};
/* Internal serialized host-to-device SRST transport. The owner must have fetched
 * and selected this command on a running engine; p->slot/ci identify that work.
 * It must dispatch each command once, and keep its immutable snapshot alive.
 * link_quiescent is an established condition, not permission to bypass SYNC
 * escape, outstanding DMA or PHY initialization. This helper does not perform
 * those operations. Pending reception must be drained/cancelled by the owner.
 * Only SRST assertion/deassertion, with header R/C flags, is implemented.
 * The current command's transferred-byte accumulator is initialized to zero.
 * No device response, diagnostics, PRDBC write, IRQ or guest-memory DMA is
 * fabricated here. ACCEPTED represents successful control-FIS delivery to the
 * actual device state machine; header C retires transmission, not diagnostics.
 * Failure leaves both objects unchanged. Reset increments device and receiver
 * generations independently; future callbacks must carry both tokens. */
enum ahci_control_result ahci_control_transmit(struct ahci_receive *,struct ata_device *,
    const struct ahci_command *,bool link_quiescent);
/* Deliver a completed SRST diagnostic response to the host receive FIFO. Both
 * generation tokens must match; runtime engine/slot state is supplied by owner.
 * ACCEPTED/IGNORED retires the device transmission, independently of later host
 * DMA publication. Busy/error retains device ownership. No diagnostics are run
 * here and no guest memory is touched. The caller supplies an independently
 * justified application-layer interrupt state, not a value derived from nIEN.
 * The owner serializes device/receiver state and syncs IRQ after publication. */
enum ahci_receive_result ahci_control_reset_response(struct ahci_receive *,struct ata_device *,
    uint64_t receiver_generation,uint64_t device_generation,bool running,bool interrupt_asserted);
#endif
