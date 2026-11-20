#ifndef CROS_BOX_AHCI_HBA_H
#define CROS_BOX_AHCI_HBA_H
#include "ahci_port.h"
#include "sata_phy.h"
/* Internal global/register router, not a complete hardware profile.
 * CAP/PxSSTS/HR/VS/CAP2 require explicit PHY binding. VS selects the 1.3.1
 * layout; CAP2 advertises no optional extensions. Production PCI attachment
 * remains unsupported. Default GHC.AE is RO one. The switchable subset starts
 * with AE=0 and resets it on HR; legacy IDE execution remains unsupported.
 * Neither subset is a complete HM75 profile.
 * Borrowed bindings are immutable and serialized. Sources synchronize IRQ
 * state after events; reads never advance devices or complete commands. */
struct ahci_hba {
    struct ahci_interrupt *irq;struct ahci_port *ports[32];bool interrupt_enable;
    bool phy_bound;struct sata_phy *phys[32];uint64_t phy_generation[32];
    uint32_t serr[32]; /* Bound PHY events: DIAG.X and DIAG.N, W1C. */
    uint32_t sctl[32]; /* DET 0/1; quiescent offline 4 -> 1; speed/IPM limits. */
    bool reset_requested;
    bool ahci_only,ahci_enabled;
};
struct ahci_hba_host { uint32_t active_links;bool bus_master,pci_interrupt_disabled; };
bool ahci_hba_init(struct ahci_hba *,struct ahci_interrupt *,struct ahci_port *const ports[32]);
/* ahci_only=false: Intel 326776-003 14.4.1.2 / AHCI 1.3.1 10.4.3.
 * Only GHC is accessible with AE=0. No AHCI DMA/command publication in that
 * state; PHY reset may advance autonomously. Disabling with live work, IRQs,
 * or enabled receive/command engines stops unsupported, without mutation.
 * This supplies mode control, not the advertised legacy IDE command engine. */
bool ahci_hba_init_mode(struct ahci_hba *,struct ahci_interrupt *,struct ahci_port *const ports[32],bool ahci_only);
/* Bind all implemented ports once, while engines and receive paths are stopped
 * with no pending work. HBA then exclusively owns PHY advancement/restart.
 * Bound gates ignore host.active_links and derive readiness from each PHY.
 * Virtual CAP: Gen1, selected mode support, PIO multiple-DRQ; optional features absent.
 * NP covers the highest implemented port; NCS/S64A derive from engine bindings.
 * Not an observed HM75 capability value or a complete compliance claim. */
bool ahci_hba_bind_phys(struct ahci_hba *,struct sata_phy *const phys[32]);
/* Complete a requested controller reset after its atomic register/device
 * reset action. Reads never retire HR. Port negotiation/diagnostics follow
 * independently. Owner must schedule promptly (AHCI timeout is one second).
 * Stale device/receiver ownership refuses completion without mutation. */
bool ahci_hba_reset_step(struct ahci_hba *);
/* Explicit optional-recovery host-state events, while a hardware port reset
 * owns a stopped engine. Caller owns actual HP2/HP5 entry and retry policy.
 * idle_retry clocks a known-quiet failed train; if due, it atomically restarts
 * PHY/ATA/receive ownership. No pending FIFO/command is discarded. Low-power
 * resume, active-link recovery and driver-controlled held reset are excluded.
 * Interval is caller-selected, >=10ms; no Intel ORM timing is inferred. */
bool ahci_hba_retry_wait_begin(struct ahci_hba *,unsigned port,uint64_t phy_generation,enum sata_retry_wait);
enum sata_phy_result ahci_hba_idle_wait(struct ahci_hba *,unsigned port,uint64_t phy_generation,uint64_t now);
enum sata_phy_result ahci_hba_idle_retry(struct ahci_hba *,unsigned port,
    uint64_t phy_generation,uint64_t now,uint64_t interval);
/* Bound reset progress only: actual timed COMRESET negation releases ATA.
 * The PHY's automatic ALIGN-timeout retry remains unsupported here; timed
 * failed-OOB retries use idle_retry above. No implicit diagnostics or I bit. */
enum sata_phy_result ahci_hba_phy_step(struct ahci_hba *,unsigned port,unsigned delivered);
enum ahci_reset_progress ahci_hba_reset_progress(struct ahci_hba *,const struct ahci_hba_host *,
    unsigned port,enum ahci_reset_interrupt);
/* Controller-reset register phase only (AHCI 1.3.1 10.4.3). Atomically resets
 * all modeled ports/IRQ state, preserving DMA bases and capability bindings.
 * Cancels host-owned work, not media effects already committed. ATA devices
 * are untouched: caller must separately implement COMRESET and link lifecycle.
 * Cannot be called during a pending guest HR request. */
bool ahci_hba_reset_registers(struct ahci_hba *);
/* Compose register reset and device-side COMRESET assertion atomically across
 * all attached ports. Captures both epochs and hands progress to each engine.
 * This is an internal owner entry, not GHC.HR completion. Bound PHYs restart
 * atomically and own timed release; without binding that remains external.
 * The diagnostic response's I policy still needs an explicit evidence-backed input.
 * Cannot be used as standalone PxSCTL reset (different register reset domain). */
bool ahci_hba_comreset_begin(struct ahci_hba *);
struct ahci_port_read ahci_hba_read(struct ahci_hba *,uint32_t offset,unsigned width);
enum ahci_engine_status ahci_hba_write(struct ahci_hba *,const struct ahci_hba_host *,uint32_t offset,unsigned width,uint32_t value);
struct ahci_issue_result ahci_hba_step(struct ahci_hba *,const struct ahci_hba_host *,unsigned port);
/* Publish an already-owned receive FIFO. HR defers publication; ordinary
 * FRE/BME and receiver ownership checks still apply. No link is fabricated. */
enum ahci_receive_result ahci_hba_receive(struct ahci_hba *,const struct ahci_hba_host *,unsigned port);
bool ahci_hba_interrupt(const struct ahci_hba *,const struct ahci_hba_host *);
#endif
