# AHCI ownership of a timed failed-OOB retry

The internal HBA now offers an explicit host wait-entry event and a quiet-time
retry operation. This connects the SATA timer to the existing hardware-reset
owner. It is not a production scheduler attachment or Intel PCS ORM exposure.
The caller still supplies the actual HP2/HP5 entry event, a known quiet interval,
and an evidence-backed retry policy. No Intel-specific retry interval is chosen.

`ahci_hba_retry_wait_begin` validates the current PHY generation, pending hardware
reset ownership, stopped engine and released software DET before forwarding the
event. `ahci_hba_idle_retry` accepts only a stalled, unqualified OOB exchange with
no outstanding command, pending FIFO, PIO or fatal taskfile state. It excludes
held software reset, global HR, disabled ports and completed/active operation.
It cannot be used for low-power resume or ordinary link-loss recovery.

Before the deadline, only the copied PHY/handshake/receiver clocks advance. At
the deadline, the operation preflights ATA COMRESET assertion, a fresh PHY exchange
and receive-token invalidation on private copies. A rejection leaves all live
state, including elapsed time, unchanged. On success, the owner commits the new
PHY and receive generations and updates the engine's saved reset epochs. ATA
COMRESET retains its established semantics: reasserting an already-held reset is
idempotent; a new assertion after release advances the device generation.

DMA bases, SControl configuration and latched interrupt causes survive. The
reset taskfile status and signature-update request follow the existing port-reset
behavior. No command or FIFO is silently dropped. A failed OOB exchange is not
PhyRdy, so restarting it does not fabricate a PhyRdy-change interrupt.

The retry's internal reset request enters HP1, then HP2 with no higher-layer
reset held. COMRESET transmission follows departure, permitted by SATA 3.0
Table 51 note 3. Actual `ahci_hba_phy_step` clocking remains necessary for the
existing timed device-release path. Negotiation, diagnostics, explicit reset-FIS
interrupt policy and receive publication remain separate operations. A timer
expiry never supplies a successful diagnostic response.

The new `test_ahci_retry.c` fails each of RESET, INIT, host WAKE and device WAKE,
checks deadline behavior, stale events, pending FIFO rejection and overflow
atomicity, then clocks real digital renegotiation and diagnostics before checking
FIS publication. Persistent lost RESET traffic exercises repeated attempts without
claiming readiness. The reset-FIS I=0 input is explicitly a transport test fixture.

The PCI wrapper must eventually own scheduling and enforce its power/decode
lifecycle around these operations. Direct HBA entry points are internal and do
not enforce PCI D3hot. The optional PCI binding is now described in `ahci-pci-retry.md`; production
scheduler attachment and a complete board policy remain unfinished. No original Link driver or firmware advancement is
claimed by these component tests.
