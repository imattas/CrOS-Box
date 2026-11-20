# AHCI PCI D0 / D3hot control

The PCI adapter has an opt-in `ahci_pci_bind_power` binding. It exposes only
PMCS at configuration offsets 74h–75h, with byte/word access. Construction starts
in D0; NSFRST reads one, and D3hot reads power-state value three. The PM
capability header, capability-list discovery, physical wake sources/routing,
D3cold, and system/bus reset are still unsupported. PME state requires the
separate wake binding described below. This is not a complete Intel PCI
personality and must not be advertised as one.

The source is Intel 326776-003 sections 5.16.9.2.3 and 14.1.29 (PDF pages
207 and 582–583), preserved with surrounding context in
`downloads/intel-sata-power-contract.txt`. The functional description requires
software to shut down devices and disable ports before entering D3hot. It
blocks memory/I/O access and interrupts in D3hot, permits an interrupt for
pending status on returning to D0, and specifies no internal reset on return.

The supported transition requires every bound PHY to be offline through DET=4,
with engines/receivers stopped and no queued transfer or reset work. Unsupported
entry leaves state unchanged. The model does not issue a standby command,
remove device power, or reset an ATA device as a side effect. Existing disabled
PHY state already provides the disconnected interface behavior; the owner must
not independently restart it while the PCI controller is in D3hot.

While in D3hot, PCI configuration remains accessible. BAR reads/writes return
`NO_DECODE` for the owning bus to handle; this component does not synthesize a
guest-visible master-abort transaction. Command scheduling, receive DMA and the
new PCI reset-response scheduler wait. Guest accesses and scheduler actions must
use the PCI wrapper; direct HBA calls do not carry PCI power state.

INTx and MSI are suppressed during D3hot. Pending status is retained. D0 restores
the INTx level, or submits one MSI when enabled and pending. Repeated D0 writes
do not resend it. If the existing MSI delivery policy rejects the message, the
power transition remains committed and the delivery fault latches; the write
returns `DELIVERY_FAILED`. No interrupt success is fabricated. Configuration,
DMA bases, device state, and PHY generation are retained rather than reset.

Without a wake binding, PME enable writes stop unsupported. PMES is initially
zero and its W1C write can clear an already-zero value. Unsupported
power states, widths, reserved fields, and unaligned accesses stop explicitly.
NSFRST is read-only one. These stops describe implementation limits, not an
assertion that physical hardware rejects identical software accesses.

`test_ahci_power.c` exercises the PCI-visible state transitions, invalid entry
atomicity, disabled MMIO/DMA, configuration retention, deferred MSI, INTx resume,
no reset on D0, repeated-write behavior, and failed MSI delivery after resume.
It initially failed because the binding API was absent, then passed after
implementation. It is part of the full Windows build. These are component
tests; original Link controller binding, disk discovery and root mounting remain
unproven.

Read-only code review found no actionable defects within this subset. The full
Windows suite completed with exit 0 and its final success marker in
`logs/native-suite-ahci-power.log`; the adjacent `.exit` records completion.
`logs/ahci-power-validation.json` pins sources, executable and validation logs.
The suite includes the original installed-system and Link diagnostic regressions.

## Optional PME latch and request

`ahci_pci_bind_wake` adds the non-IDE PMCS wake-state contract before PCI
programming. It does not create a physical wake source or publish a capability
header. The platform owner must supply a qualified D3hot wake event through
`ahci_pci_wake_event` and separately route the request returned by
`ahci_pci_pme`. Neither operation changes the controller's power state or
generates an AHCI MSI/INTx. D0 events and events without a binding are rejected
without mutation. The source is Intel 326776-003 section 14.1.29: status latches
on a wake request, and status together with PME enable produces the PME request.

PMES latches even with PMEE clear. PMEE masks the request without clearing
status; enabling it with pending status exposes the request. D0 resume retains
both bits. Software clears PMES with W1C. Only bytes actually written contribute
to that clear: a low-byte power write cannot accidentally clear status from the
high byte's merged readback. Invalid writes are rejected before changing either
bit or the power state. HBA reset does not modify this PCI-owned context;
SCC/IDE changes and bus/system reset remain outside the implemented subset.

The expanded power regression checks masked and repeated wake events, enable
and disable with pending status, byte-write isolation, invalid-write atomicity,
D0 retention, W1C, and separation from the normal AHCI interrupt path. It failed
against the implementation without the new API, then passed after implementation.
This is register/device-model evidence; no physical wake routing, system resume,
or original-driver integration has been demonstrated.

Read-only review found no actionable defects. The full Windows suite completed
with exit 0 and its final success marker in `logs/native-suite-ahci-pme.log`;
the adjacent `.exit` records completion. This run includes the expanded PME
tests. Earlier `ahci-power-validation.json` describes the pre-PME implementation;
the current reproducibility manifest hashes the new source, executable and log.
