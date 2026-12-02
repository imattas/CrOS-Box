#ifndef CROS_BOX_AHCI_ISSUE_H
#define CROS_BOX_AHCI_ISSUE_H
#include "ahci_dma_read.h"
/* Serialized non-NCQ issue owner. Receiver is borrowed and must not move.
 * Initialization binds existing quiescent state, not power-on/PHY emulation.
 * Register/engine owner supplies real gates; none are manufactured here. */
struct ahci_issue {
    struct ahci_receive *receiver;
    uint64_t generation;
    unsigned slots,cursor,current_slot;
};
struct ahci_issue_gates { bool ahci_enabled,start,receive,link_active,bus_master; };
enum ahci_issue_status { AHCI_ISSUE_IDLE,AHCI_ISSUE_WAIT,AHCI_ISSUE_COMPLETE,
    AHCI_ISSUE_INVALID,AHCI_ISSUE_STALE,AHCI_ISSUE_STOP,
    AHCI_ISSUE_CONTROL_TRANSMITTED,AHCI_ISSUE_CONTROL_STOP,AHCI_ISSUE_DEVICE_ERROR };
struct ahci_issue_result {
    enum ahci_issue_status status;
    unsigned slot; /* 32 when no command was selected */
    enum ahci_dma_read_status dispatch; /* meaningful for COMPLETE/STOP/DEVICE_ERROR */
};
/* Zero-initialize the issue object once; reinitialization is rejected. */
bool ahci_issue_init(struct ahci_issue *,struct ahci_receive *,unsigned slots);
/* PxCI write-one-set, without fetching or executing guest memory. Invalid
 * stopped/disabled writes or bits outside the configured slots stop explicitly.
 * No behavior is assigned to those software-contract violations. */
bool ahci_issue_write(struct ahci_issue *,const struct ahci_issue_gates *,uint32_t bits);
/* At most one supported ATA command or SRST control FIS per call. DEVICE_ERROR
 * means a published device error with CI retained, not successful retirement.
 * CONTROL_TRANSMITTED
 * means device control delivery, not reset diagnostics or response completion.
 * CONTROL_STOP retains the queue on rejected control delivery; dispatch is not
 * meaningful for these two control statuses. The device need not be ready for
 * control delivery. Receiver generation rebinding follows successful SRST.
 * The supported serialized non-NCQ path has no outstanding link/DMA work at
 * selection; wire collisions, asynchronous SYNC escape and error recovery are
 * not modeled. Completion syncs no IRQ itself: the owner
 * must call ahci_interrupt_sync before presenting its registers/line. Unsupported
 * commands stop with CI retained and diagnostic slot returned, not fake success. */
struct ahci_issue_result ahci_issue_step(struct ahci_issue *,const struct ahci_issue_gates *,
    struct ata_device *,struct guest_memory *);
/* Commit ST falling-edge work only after owner has established a quiescent
 * engine. A published non-busy taskfile error may be discarded here; normal
 * active receive/command work is rejected, without pretending to drain it or
 * update CR/FR. Clears CI/current slot and resets selection cursor, invalidates old receiver
 * tokens; leaves fatal-error wait state, preserves ATA state, TFD, signature,
 * interrupt causes, guest PRDBC/FIS memory and DMA base addresses.
 * HBA/COMRESET/SRST are separate lifecycle operations. */
bool ahci_issue_quiesced_stop(struct ahci_issue *);
#endif
