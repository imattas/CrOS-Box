#ifndef CROS_BOX_AHCI_ENGINE_H
#define CROS_BOX_AHCI_ENGINE_H
#include "ahci_issue.h"
/* Internal, serialized owner for synchronous non-NCQ operation. Zero-init once.
 * All borrowed objects/RAM remain stable; no caller mutates bases, issue state,
 * or engine flags behind this owner. PHY, HBA reset and PCI/MMIO remain external.
 * Stops with in-flight command/FIS work are explicitly unsupported, not fake
 * drain completion. Stopped-port receive FIFOs survive FRE disable/relocation.
 * IRQ owner must sync after receive publication or command completion, before
 * presenting interrupt registers/line to the guest. No IRQ routing is owned here. */
struct ahci_engine {
    struct ahci_issue issue;
    struct guest_memory *memory;
    struct ata_device *device;
    bool start,receive,command_running,fis_running;
    bool reset_pending,reset_hardware;
    uint64_t reset_receiver_generation,reset_device_generation;
};
struct ahci_engine_host { bool ahci_enabled,link_active,bus_master; };
enum ahci_engine_status { AHCI_ENGINE_OK,AHCI_ENGINE_INVALID,AHCI_ENGINE_UNSUPPORTED };
struct ahci_engine_view { enum ahci_engine_status status;uint32_t command; };
bool ahci_engine_init(struct ahci_engine *,struct ahci_receive *,struct guest_memory *,struct ata_device *,unsigned slots);
/* Internal HBA-reset register phase for this synchronous engine. Requires a
 * serialized owner; invalidates queued/FIFO/PIO work without publishing DMA.
 * Preserves CLB/FB and capability bindings, leaves ATA device/media untouched.
 * Not COMRESET, not a completed port reset, and not authorization to clear HR. */
bool ahci_engine_reset_registers(struct ahci_engine *);
/* Transport-owner release of an HBA-coordinated COMRESET. Both captured
 * epochs must match; does not declare link readiness or run diagnostics.
 * Caller owns actual PHY signaling/timing; this is not a timer bypass. */
bool ahci_engine_comreset_release(struct ahci_engine *,uint64_t receiver_generation,uint64_t device_generation);
/* Validated configuration helpers, not raw MMIO reserved-bit semantics. */
bool ahci_engine_base(struct ahci_engine *,bool fis,uint64_t address);
/* Raw split-register programming masks RO alignment bits and ignores upper
 * writes without S64A. RAM validation is deferred until activation. */
enum ahci_engine_status ahci_engine_base_register(struct ahci_engine *,bool fis,bool upper,uint32_t value);
enum ahci_engine_status ahci_engine_control(struct ahci_engine *,const struct ahci_engine_host *,bool start,bool receive);
/* Pure observation. No DMA, state transition or implied completion. Only the
 * implemented ST/FRE/CR/FR/CCS fields are returned; not a complete PxCMD profile. */
struct ahci_engine_view ahci_engine_view(const struct ahci_engine *);
enum ahci_receive_result ahci_engine_d2h(struct ahci_engine *,const uint8_t *,size_t);
enum ahci_receive_result ahci_engine_receive(struct ahci_engine *,const struct ahci_engine_host *);
bool ahci_engine_issue(struct ahci_engine *,const struct ahci_engine_host *,uint32_t bits);
struct ahci_issue_result ahci_engine_step(struct ahci_engine *,const struct ahci_engine_host *);
enum ahci_reset_interrupt { AHCI_RESET_INTERRUPT_UNKNOWN,AHCI_RESET_INTERRUPT_CLEAR,AHCI_RESET_INTERRUPT_ASSERTED };
enum ahci_reset_progress { AHCI_RESET_IDLE,AHCI_RESET_WAIT,AHCI_RESET_DIAGNOSED,
    AHCI_RESET_NEEDS_INTERRUPT,AHCI_RESET_DELIVERED,AHCI_RESET_STALE,AHCI_RESET_STOP };
/* Scheduler-owned progress for SRST or HBA-coordinated COMRESET. One phase per
 * call: actual backend diagnostics, then response delivery to receive FIFO.
 * Hardware reset uses a stopped command engine and waits while held; the
 * caller must supply genuine link readiness after transport release.
 * UNKNOWN never selects an interrupt value. The application supplies evidence-
 * backed interrupt state before delivery. Neither phase performs host DMA;
 * ahci_engine_receive separately publishes the accepted response. */
enum ahci_reset_progress ahci_engine_reset_progress(struct ahci_engine *,const struct ahci_engine_host *,enum ahci_reset_interrupt);
#endif
