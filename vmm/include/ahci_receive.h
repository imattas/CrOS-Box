#ifndef CROS_BOX_AHCI_RECEIVE_H
#define CROS_BOX_AHCI_RECEIVE_H
#include "crosvm.h"
#include <stdbool.h>

enum ahci_receive_result {
    AHCI_RECEIVE_ACCEPTED, AHCI_RECEIVE_IGNORED, AHCI_RECEIVE_BUSY,
    AHCI_RECEIVE_PUBLISHED, AHCI_RECEIVE_DEFERRED, AHCI_RECEIVE_REJECTED,
    AHCI_RECEIVE_UNSUPPORTED, AHCI_RECEIVE_DMA_FAULT
};
/* Internal serialized D2H substate for a single directly attached device.
 * Also shared with ahci_pio for mutually exclusive PIO receive ownership.
 * No PMP/FBS, CCC, NCQ, PHY, MMIO register interface or global interrupt model.
 * The owner supplies actual port/command state, not synthetic ready defaults.
 * Zero-initialize once. Configuration and command state must remain stable while
 * pending, except configuring FB before enabling a stopped receive engine.
 * Engine stop/reset must explicitly invalidate pending work before reusing it.
 * interrupt_status is accumulated PxIS causes, not an interrupt line. */
struct ahci_receive {
    uint64_t generation,command_list,fis_base;
    uint32_t tfd,signature,ci,interrupt_status,transferred;
    unsigned slot; /* 0..31 active, 32 none */
    bool address64,update_signature,fatal_taskfile;
    bool pending,running;
    bool pio_active,pio_interrupt,pio_input;
    uint16_t pio_count;
    uint8_t pio_status,pio_error;
    uint8_t fis[20];
};
/* ACCEPTED transfers ownership to this FIFO, not guest memory. IGNORED means
 * transport acceptance without taskfile ownership. Both permit the sender to
 * retire its transmission. Every other result leaves sender ownership intact.
 * The raw FIS must come from a separately modeled device; this layer does not
 * invent reset status, the I bit, or suppress I based on nIEN. */
enum ahci_receive_result ahci_receive_d2h(struct ahci_receive *,uint64_t generation,
    bool running,const uint8_t *fis,size_t length);
/* FRE gates stopped-port publication. Running without FRE is unsupported,
 * not a valid waiting state. Stable guest RAM is required. DMA_FAULT is an internal
 * stop with FIFO retained; a future HBA must map it to documented error behavior.
 * This is not permission to retry indefinitely instead of exposing a bus fault.
 * No guest/register mutation on a publication failure. */
enum ahci_receive_result ahci_receive_publish(struct ahci_receive *,struct guest_memory *,
    uint64_t generation,bool receive_enabled);
/* Cancel old FIFO work using a strictly newer token. Does not emulate a whole
 * HBA/port reset, clear interrupt causes, or clear fatal-taskfile recovery state.
 * The owning controller must separately perform the appropriate reset domain. */
bool ahci_receive_invalidate(struct ahci_receive *,uint64_t new_generation);
#endif
