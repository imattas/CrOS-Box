#ifndef CROS_BOX_AHCI_PCI_H
#define CROS_BOX_AHCI_PCI_H
#include "ahci_hba.h"
#include "pch_sata_ports.h"
#include "pci_memory_bar.h"
/* Partial PCI adapter, not an enumeratable identity/profile or bus attachment.
 * Supports command MSE/BME/ID, optional IOSE, and 32-bit non-prefetchable BAR5.
 * Optional MSI register subset at 80h and documented capability metadata;
 * identity and unknown FLR capability bits remain explicit stops. Optional PMCS D0/D3hot subset at 74h.
 * Config supports byte/word command and byte/word/dword BAR accesses; MMIO
 * supports the HBA's DWORD subset. Bus owner handles collisions and no-decode.
 * Borrowed HBA and bindings stay serialized/stable. BME fall preflights all
 * engine stops before committing anything; unsupported drains stop atomically. */
typedef bool (*ahci_pci_msi_sink)(void *,uint32_t address,uint16_t data);
struct ahci_pci {
    struct ahci_hba *hba;struct pci_memory_bar abar;uint16_t command,status_errors;
    ahci_pci_msi_sink msi_sink;void *msi_context;
    uint32_t msi_address;uint16_t msi_data;bool msi_enable,msi_failed;
    bool power_bound,d3hot;
    bool wake_bound,pme_enable,pme_status;
    struct pch_sata_ports pcs;uint64_t retry_interval;
    bool capabilities_bound,sata_next_written;uint8_t sata_next,flr_id;
    bool io_bound;uint16_t io_base,io_index;
    uint16_t legacy_base[4];
};
/* Bound capability metadata enables PCISTS. Owner reports actual PCI interface
 * parity/master-abort events only; ATA errors and unsupported emulator accesses
 * are not PCI errors. Parity-response command bit 6 and DPED event semantics
 * remain unsupported. AHCI HR retains PCI error latches; full reset is separate. */
enum ahci_pci_error { AHCI_PCI_PARITY_ERROR,AHCI_PCI_MASTER_ABORT };
bool ahci_pci_report_error(struct ahci_pci *,enum ahci_pci_error);
enum ahci_pci_status { AHCI_PCI_OK,AHCI_PCI_NO_DECODE,AHCI_PCI_UNSUPPORTED,AHCI_PCI_INVALID,AHCI_PCI_DELIVERY_FAILED };
struct ahci_pci_read { enum ahci_pci_status status;uint32_t value; };
/* Optional documented non-IDE capability metadata. Bind after power, wake,
 * I/O window and MSI, before programming. Also exposes BAR0-3 configuration
 * storage (8/4/8/4-byte legacy I/O resources), not legacy I/O execution.
 * HR retains these BARs; platform/FLR resets remain unsupported.
 * Owner supplies a coherent fixed GCS
 * snapshot; bit 12 selects AF/vendor format. Dynamic GCS/IDE changes unsupported.
 * SATA NEXT is write-once, including same-value writes, and survives AHCI HR.
 * Unknown B3 flags/version remain unsupported, including crossing reads.
 * This is a partial discovery contract, not a complete PCI hardware profile. */
bool ahci_pci_bind_capabilities(struct ahci_pci *,uint32_t gcs);
/* Optional non-IDE PCS handoff at 92h. Intel 326776-003 14.1.35 requires
 * firmware to enable supported ports before AHCI OS handoff. Bind before PCI
 * programming, with all PHYs bound and engines quiescent; allowed must match
 * implemented ports (at most six). No detection or ATA readiness is fabricated.
 * Enable changes remain unsupported. ORM=1 needs the separate retry binding.
 * Owner calls observe after an actual PHY event with its current generation;
 * pure config reads never detect devices. COMINIT/ready observations latch
 * presence, absence does not clear it. HR preserves PCS. Full board reset,
 * mutable port topology and independently bypassing this owner are unsupported. */
bool ahci_pci_bind_pcs_handoff(struct ahci_pci *,uint8_t allowed);
/* Optional timed failed-OOB retry owner. Bind after PCS, before PCI programming,
 * while quiescent. Caller selects an interval >=10ms; no physical Intel value
 * is inferred. ORM writes may change policy only while engines/reset work are
 * quiescent. ORM=0 clocks idle without retry; ORM=1 uses coordinated HBA reset.
 * Owner must supply actual HP2/HP5 events and known-quiet intervals. Schedule
 * through these wrappers: D3hot freezes PHY/reset work, MSI faults stop it.
 * PHY events latch PCS presence even if their IRQ delivery then fails. This
 * does not attach a runtime, implement ASR/resume or handle ALIGN-timeout retry. */
bool ahci_pci_bind_retry(struct ahci_pci *,uint64_t interval);
bool ahci_pci_retry_wait_begin(struct ahci_pci *,unsigned port,uint64_t generation,enum sata_retry_wait);
enum sata_phy_result ahci_pci_phy_step(struct ahci_pci *,unsigned port,unsigned delivered);
enum sata_phy_result ahci_pci_oob_idle(struct ahci_pci *,unsigned port,uint64_t generation,uint64_t now);

bool ahci_pci_pcs_observe(struct ahci_pci *,unsigned port,uint64_t phy_generation);
bool ahci_pci_init(struct ahci_pci *,struct ahci_hba *,uint64_t size,uint64_t base);
/* Optional non-IDE LBAR (PCI 20h, 32 bytes, 16-bit I/O space) and AIR/AIDR
 * at +10h/+14h, Intel 326776-003 14.1.15/14.2.4-5. Bind before command
 * programming; shared AHCI state and guards, IOSE independently gates decode.
 * DWORD I/O only; byte/word register side effects and bus-master IDE registers
 * remain explicit stops. Not a complete legacy controller or PCI personality. */
bool ahci_pci_bind_io_window(struct ahci_pci *,uint16_t base);
struct ahci_pci_read ahci_pci_io_read(struct ahci_pci *,uint16_t port,unsigned width);
enum ahci_pci_status ahci_pci_io_write(struct ahci_pci *,uint32_t active_links,
    uint16_t port,unsigned width,uint32_t value);
/* Bind before programming PCI command/IRQ state, with all PHYs bound. PMCS
 * supports D0/D3hot and NSFRST=1; metadata needs separate capability binding. PME needs
 * separate wake binding; D3cold and bus/system reset remain unsupported. D3 entry needs
 * stopped engines, no transfer/reset work, and every PHY disabled via DET=4.
 * Owner must route guest accesses and DMA scheduling through this wrapper;
 * direct HBA operations bypass its power gates. PHYs must remain disabled
 * until the guest resumes D0 and explicitly restarts them. No ATA standby
 * command, device power removal, or implicit reset is synthesized. */
bool ahci_pci_bind_power(struct ahci_pci *);
/* Optional non-IDE PMCS wake-latch contract, bound before PCI programming.
 * Owner supplies only qualified D3hot wake events, then routes the PME level
 * separately from AHCI MSI/INTx. No physical wake source, routing, or system
 * resume is synthesized here. SCC/IDE transitions are outside this subset.
 * PMES latches even when masked; PMEE gates PME. W1C, not D0/HR, clears PMES. */
bool ahci_pci_bind_wake(struct ahci_pci *);
bool ahci_pci_wake_event(struct ahci_pci *);
bool ahci_pci_pme(const struct ahci_pci *);
/* Bind once before IRQ enables/status. PCI/HBA/IRQ/context must remain stable
 * and serialized. Sink validates/routes the raw message and returns delivery
 * acceptance; it must not re-enter or mutate devices. No fallback/retry on
 * failure: fault latches until teardown, preserving possibly committed I/O.
 * Writes return DELIVERY_FAILED; step returns STOP; receive returns REJECTED.
 * Call msi_failed to distinguish a delivery fault, including after direct HBA
 * scheduler operations. Reads remain available for diagnosis. A successful
 * sink call is not proof that a guest handler ran.
 * Fixed 32-bit single MSI subset derived from Intel 326776-003. This does not
 * make the AHCI-only adapter an enumeratable Intel profile. Mode changes with
 * pending IS, unmasking pending IS, and live message edits stop unsupported.
 * An MSI event with BME clear latches a fault; deferred-message handling is
 * not modeled. This is an explicit stop, not a hardware fault claim.
 * Enabling MSI with AE=0, or voluntarily clearing AE while MSI is enabled,
 * stops unsupported. PCI MSI state survives AHCI HR and bound D3hot; cold/bus
 * reset is not implemented. Guest GHC accesses must go through this PCI wrapper
 * to enforce the cross-device MSI/mode preconditions. */
bool ahci_pci_bind_msi(struct ahci_pci *,ahci_pci_msi_sink,void *context);
bool ahci_pci_msi_failed(const struct ahci_pci *);
struct ahci_pci_read ahci_pci_config_read(struct ahci_pci *,unsigned offset,unsigned width);
enum ahci_pci_status ahci_pci_config_write(struct ahci_pci *,unsigned offset,unsigned width,uint32_t value);
struct ahci_pci_read ahci_pci_mmio_read(struct ahci_pci *,uint64_t address,unsigned width);
enum ahci_pci_status ahci_pci_mmio_write(struct ahci_pci *,uint32_t active_links,uint64_t address,unsigned width,uint32_t value);
struct ahci_issue_result ahci_pci_step(struct ahci_pci *,uint32_t active_links,unsigned port);
/* Scheduler receive publication derives BME from PCI command, independent
 * of MMIO MSE. The FIFO already owns the received FIS; no caller link mask or
 * manually supplied bus-master state is accepted. Does not create a response. */
enum ahci_receive_result ahci_pci_receive(struct ahci_pci *,unsigned port);
enum ahci_reset_progress ahci_pci_reset_progress(struct ahci_pci *,uint32_t active_links,
    unsigned port,enum ahci_reset_interrupt);
bool ahci_pci_interrupt(const struct ahci_pci *);
#endif
