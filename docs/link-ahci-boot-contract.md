# Link AHCI discovery and completion contract

Status: partial device-model implementation and source-derived requirements;
no successful Link storage discovery or boot. Original guest files remain
unchanged. Sections below record implementation milestones and their limits.

## Opt-in native WHP attachment (2026-12-03)

The native WHP owner now has an experimental `--link-ahci-disk READONLY_IMAGE`
attachment. It exposes the published Link SATA function at `00:1f.2` as
`8086:1e03`, maps the model's BAR5 at `0xd3000000`, and binds one ATA disk to a
read-only file backend. AHCI command DMA uses the existing guest-memory bounds
checks. The selected disk image must be a regular, sector-aligned file; this
option does not replace or modify the ChromeOS source image.

`tests/test_link_ahci_profile.c` checks the board-specific PCI ID/BDF wrapper
and verifies that revision/class access remains unsupported. The synthetic
WHP AHCI guest test additionally exercises PCI ID discovery, IDENTIFY, a sector
read, and invalid-PRD rejection. These are component and synthetic-guest
results; the original Link kernel has not discovered this runtime attachment.

The owner intentionally stops if initialization requires the unresolved
response-FIS interrupt bit or if an AHCI interrupt becomes pending. Link's
board-specific PCI revision/class, PCH interrupt route, and reset-response
policy remain unsupported. The Link kernel's earlier CPU/MSR boundary also
remains, so this does not establish L1 controller discovery, L2 disk discovery,
L3 root-filesystem mounting, or normal ChromeOS boot.

## Quiescent SControl offline integration (2026-11-20 UTC)

The HBA now accepts DET=4 through the existing PCI/MMIO adapter for a stopped,
quiescent port. This connects the host-PHY operation below to the speed-change
prefix in the pinned original `sata_link_hardreset` source. The register and PHY
basis is SATA 3.0 sections 4.1.84/14.1.1/14.1.3 and AHCI 1.3.1 section 3.3.11;
PhyRdy-change reporting uses the existing SError.N/PxIS.PRCS owner.

Entry preflights private PHY/receiver copies, advances both cancellation
generations, and preserves the ATA device, taskfile, signature, DMA bases, FRE,
interrupt enables and other ports. A previously ready link going offline sets
SError.N and its reflected PRCS cause. Repeated DET=4 can update speed/power
restrictions without restarting the PHY. Register reads do not advance time.
Offline scheduler calls wait, and the existing active-link gate prevents I/O.

DET=4 to DET=1 enters the real held-COMRESET path; DET=1 to DET=0 then releases
that exchange. The combined test now exercises 304h -> 314h -> 311h -> 310h,
negotiation, diagnostics, SRST, IDENTIFY and an actual backend read. All four
reset-response I-bit fixture combinations remain covered; UNKNOWN still stops.
These are host-issued PCI/MMIO operations, not original-kernel instructions.

Offline requests with ST/CR set, pending reset, queued commands, active receive
work or fatal taskfile work remain unsupported without mutation. Direct
DET=4 to DET=0 remains unsupported: asynchronous re-enable/detection is not
implemented by silently starting COMRESET. Therefore this change is not a full
offline/recovery implementation or a guarantee that the original driver's
eventual runtime sequence is supported.

The new sequence initially failed at its first DET=4 write. After implementation,
the test's expected command-step result was corrected from IDLE to WAIT to match
the existing stopped/link-inactive gate. Focused HBA and reset-chain tests then
passed, including overflow/failure atomicity, other-port preservation, and
SError-owned interrupt acknowledgment. Original Link L1/L2/L3 remain unproven.

Review identified asserted SRST as another unfinished reset: its command can
retire before negation, leaving `reset_pending` false. The guard now rejects
`ATA_DEVICE_RESET_ASSERTED` explicitly. A separate regression trajectory sends
the SRST FIS, clears ST, and verifies DET=4 rejection without device/receiver/PHY
mutation. This failed before the guard and passed afterward. The ordinary
SRST-negation/IDENTIFY/read trajectory remains separately exercised; the test
does not pretend that this stopped SRST state can restart the engine normally.
Follow-up review found no further actionable issues.

Final validation: `logs/native-suite-ahci-offline-final.log` / `.exit` records
full native Windows suite exit 0 and the final success marker; wrapper 10184
was confirmed terminal. This run rebuilt and tested the reviewed SRST fix.
The earlier passing `native-suite-ahci-offline` run used the pre-fix build
and is not the final validation result. The runs were serialized. No source
or test changes occurred during the final run.

## Internal host-PHY offline lifecycle (2026-11-20 UTC)

The original driver's speed-reconfiguration path can request DET=4 before
COMRESET. The new `sata_phy_offline` operation provides the PHY prerequisite,
using SATA 3.0 sections 4.1.84, 14.1.1 and 14.1.3 (preserved source provenance
in `ata-reset-source-inventory.json`). Offline means host transmission and
detection are disabled; it is not an ATA reset or a successful link negotiation.

Entry cancels the current exchange generation, stops host output/readiness,
and exposes SStatus DET=4 with no active speed/power indication. Peer state
is retained. Calls to the paired exchange step wait without consuming incoming
activity; stale-generation calls reject. This model does not simulate autonomous
device recovery while disconnected. A fresh explicit PHY restart clears the
offline state and requires the normal reset/negotiation exchange again.
Repeated entry at the same modeled time is idempotent; backwards time and
generation overflow reject without mutation.

Permanent PHY tests exercise entry at each of 56 initialization/ready
boundaries, host silence, retained device state, all delivery masks, stale work,
idempotence, failed ownership, overflow and renegotiation. The initial test
failed to compile without the API; the implementation passed the focused run.

This is an internal operation, not guest-visible DET=4 support. The HBA still
rejects that write. Its future owner must coordinate command cancellation,
receiver generations, COMRESET release and PhyRdy-change interrupts before
calling the new API; mutating a bound PHY behind the HBA would invalidate its
ownership checks. No original guest storage gate has been crossed.

Validation: read-only review found no actionable issues. The full native
Windows suite finished with exit 0 and its final success marker in
`logs/native-suite-sata-offline.log` / `.exit`; the wrapper process (18660)
was confirmed terminal. Implementation and tests were unchanged during that
run. Passing these tests does not demonstrate guest-visible offline control,
original Link AHCI discovery, a root mount or a graphical desktop.

## PCI-owned receive publication (2026-11-19)

`ahci_pci_receive` now derives bus-master enable from the PCI command register
and routes an already-owned FIS through `ahci_hba_receive` and the port receive
path. The scheduler no longer needs to manufacture a receive-side host fixture.
The HBA wrapper rejects invalid/unimplemented ports, defers during pending HR,
and retains the existing FRE/BME, ownership and IRQ synchronization checks.
It does not synthesize a device response or select the reset I bit.

The combined reset-chain test now uses this entry point for both hard-reset
and SRST response publication. It verifies deferred DMA with PCI BME cleared,
deferred reception with FRE cleared, successful publication with MSE cleared
and BME set, ignored empty-FIFO calls, invalid ports/null rejection and pending
HR deferral. All four I-bit fixture combinations passed the focused run.
MSE controls register decoding; it is not treated as a bus-master DMA gate.

This supersedes the earlier test's manually supplied receive host state.
Diagnostic/PHY progression still uses explicit scheduler calls and is not
attached to the production WHP loop. Original Link driver execution and its
L1/L2/L3 milestones remain unproven.

Validation: read-only review found no actionable defects. The full native
Windows suite completed with exit 0 and its final success marker in
`logs/native-suite-ahci-pci-receive.log` / `.exit`. Implementation and tests
were unchanged during the run. This does not establish original Link storage
driver execution, disk discovery or root mounting.

## Composed reset-to-I/O regression (2026-11-19)

`test_ahci_reset_chain.c` now connects the previously separate stages through
the PCI/AHCI model. It starts an uninitialized ATA device and a fresh PHY,
asserts port reset through MMIO, clocks over one millisecond of held signaling,
releases and negotiates, runs backend diagnostics, publishes the response,
starts the command engine, sends SRST assertion/deassertion control FISes,
then executes IDENTIFY and READ DMA EXT against real backing bytes.

All four combinations of COMRESET-response and SRST-response I=0/I=1 run as
explicit fixtures. UNKNOWN remains blocked at both diagnostic response points.
Stopped-port publication preserves the distinction from running-command
completion: no hard-reset DHRS is fabricated, while SRST completion retires
CI and raises DHRS only for its supplied I=1 fixture. The test checks signature,
taskfile, interrupt acknowledgment, identity/default modes and actual read data.
It also verifies that BME-disabled receive publication defers and that engine
start rejects a pending initial response. At that earlier stage the receive host input was explicit; the PCI-owned
publication follow-up above removes that fixture dependency. This still is
not a production WHP scheduler integration claim.

The test replays host operations identified in the original source, not the
original guest instructions. It does not replay the intervening SRST sleep,
choose an endpoint interrupt policy, install ChromeOS or read its GPT/root.
Consequently it establishes model composition, not Link L1/L2/L3. No production
implementation change was needed for this sequence. The test is registered in
the permanent Windows build; focused execution passed and read-only review
found no actionable defects. Full-suite validation is recorded below.

Final validation: full native Windows suite exit 0 with the final success
marker in `logs/native-suite-ahci-reset-chain.log` / `.exit`. Source and tests
were unchanged during the run. This validates model composition and retained
regressions; original Link disk discovery/root mounting remain unproven.

## Original-driver reset decisions (2026-11-19)

A source audit and a reproducible host probe narrow the next integration
requirements. This does not execute the original Google kernel or observe an
actual guest transaction. The probe compiles two original decision-function
bodies with explicitly synthetic port/link predicates and flag values; it
opens no guest images and performs no MMIO or reset signaling.

Pinned source commit: `4e8877d9fb53d62ccb8f1be73f3d11452f6fb495`.
The newly preserved [libata-eh.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/4e8877d9fb53d62ccb8f1be73f3d11452f6fb495/drivers/ata/libata-eh.c)
has SHA-256 `51b65c365476f477cbddfbf2332209213a562e1b4939753b253ca08438578f26`.
The existing libata-core hash is checked by the probe as well. The web reader
could not open the source; the official Gitiles TEXT endpoint supplied the
base64 source directly. No branch-tip source is substituted.

| Condition supplied to original decision function | Observed host-probe result |
| --- | --- |
| Unrestricted speed mask, reset SPD=0 | No speed reconfiguration |
| Gen1 ceiling, SPD=1 already selected | No speed reconfiguration |
| Gen1 ceiling, SPD=0 or SPD=3 | Speed reconfiguration required |
| Online, ordinary flags, hardreset returns -EAGAIN | Follow-up SRST required |
| Same return with NO_SRST or offline link | No follow-up SRST |
| Successful reset, no PMP | No follow-up SRST |
| Successful reset, PMP host link | Follow-up SRST required |

The original `sata_link_hardreset` writes DET=4 only when speed reconfiguration
is needed, then writes DET=1 and waits at least one millisecond. Resume writes
DET=0, verifies readback and debounces link status. With the unrestricted speed
mask and SControl's reset value, this source path does not require offline
mode. This is conditional reasoning, not proof of the eventual Link runtime
configuration. Speed limits or recovery may still require the missing DET=4.

The original `ahci_hardreset` returns -EAGAIN whenever its link is online.
`ata_eh_followup_srst_needed` and its caller then select the registered softreset
callback unless the exceptions above apply. Thus removing PMP support alone
does not eliminate follow-up SRST on this driver. `ahci_do_softreset` sends
the SRST assertion with RESET/CLEAR_BUSY header flags, waits one millisecond,
sends deassertion, and waits for readiness before classification.

Next integration focus: join COMRESET, diagnostic response publication,
command-engine restart and that SRST sequence. Both reset-response transitions
must retain the explicit unresolved I-bit policy. Do not use NO_SRST or alter
the guest driver to avoid the dependency. Current tests exercise pieces of this
sequence separately; no original-driver trace or L1/L2/L3 result is established.

Reproduce: `python tools/probe_link_reset_decisions.py`. It checks pinned
source hashes, compiles with warnings as errors, executes under a ten-second
timeout and records source/generated hashes and nine observed cases in
`logs/link-reset-decisions.json`. All nine cases matched on this run. No
production device code changed; the last full Windows suite remains the
passing `native-suite-ahci-sctl` run for `a19b8db`.

## Guest port-reset control (2026-11-19)

The PHY-bound HBA now implements PxSCTL DET=1 assertion and DET=0 release
for a stopped, quiescent port. This follows [AHCI 1.3.1 sections 3.3.11,
5.3.2.14 and 10.4.2](https://www.intel.com/content/dam/www/public/us/en/documents/technical-specifications/serial-ata-ahci-spec-rev1-3-1.pdf).
Assertion preserves DMA bases, FRE/FR, interrupt configuration and pending
interrupt causes, the previous signature and the taskfile error byte. It resets
STS to 7Fh, requests a new signature and starts held COMRESET. Other ports are
untouched. A previously ready link falling down latches its PhyRdy-change
cause. Repeated DET=1 does not restart the exchange.

Release changes the held signal request; ATA remains held until the clocked
PHY observes COMRESET negation. COMINIT and negotiated readiness retain their
existing event paths. Diagnostics then run independently; UNKNOWN reset I-bit
policy still prevents response delivery. Reads never clock the wire.

SPD ceilings 0-3 are accepted because every allowed ceiling includes the
single implemented Gen1 rate. IPM restrictions 0-7 are retained; no power-state
entry is implemented or advertised. Upper read-only fields ignore writes.
Unsupported/reserved DET values, including offline DET=4, reject explicitly.
Controller HR resets SControl; port reset does not perform a controller reset.

This implementation requires ST/CR clear and no queued command, pending FIFO,
active PIO or unrecovered fatal taskfile. It rejects those cases rather than
silently dropping work. Receiver/device/PHY copies are preflighted before
mutation, including generation overflow. If ATA is already held, its reset
assertion is idempotent: the device epoch stays unchanged, while receiver
and PHY epochs advance. Port reset cannot yet recover an
engine that remains hung after ST-clear. Production WHP attachment is pending.

The HBA tests cover preserved registers, IRQ causes, an independent port,
repeated assertion, read purity, malformed accesses and atomic rejection of
pending reception or exhausted epochs. The PCI test clocks 4704 held spans
(over 1 ms), releases through MMIO, then observes 55 actual negotiation steps
before diagnostics become eligible. Guest RAM and committed media remain
unchanged. It also checks that a subsequent HR resets SControl. These are
component tests, not original Link driver binding or disk discovery.

Validation: independent read-only review found no correctness defect in this
scope. Full native Windows suite completed with exit 0 and the final success
marker in `logs/native-suite-ahci-sctl.log` / `.exit`. Source and tests were
unchanged during that run. Original Link L1/L2/L3 remain unachieved.

## Initial capability discovery (2026-11-19)

The PHY-bound virtual HBA now exposes VS=00010301h at offset 10h and CAP2=0
at offset 24h. These are read-only, remain stable across controller reset,
and do not advance the PHY or ATA device. Unbound fixtures retain explicit
unsupported responses. Invalid widths/alignment still reject. Pending HR
retains the existing restriction on register writes other than GHC.

The selected layout follows [AHCI 1.3.1 sections 3.1.5.6 and 3.1.10](https://www.intel.com/content/dam/www/public/us/en/documents/technical-specifications/serial-ata-ahci-spec-rev1-3-1.pdf).
CAP2 advertises no BIOS/OS ownership handoff, NVMHCI, automatic partial-to-slumber
transition, or device-sleep extension. BOHC remains unimplemented. This is the
development target's version encoding, not a measured HM75 register value or
proof that all mandatory requirements have been implemented. In particular,
PxSCTL and the complete platform/PCI profile are still missing.

The PCI test replays the read order and version gate in the pinned original
`link-libahci.c:ahci_save_initial_config`: CAP, PI, VS, then CAP2 for version
1.2 or later. It checks the values and read-only behavior through the adapter.
The HBA test covers invalid accesses and version/capability retention with
HR pending and after its scheduled completion. These are host-side source
replays, not execution of Google's driver, and establish none of L1/L2/L3.

The reset-response I-bit investigation produced no new evidence; retain the
explicit UNKNOWN policy described in `sata-device-reset-design.md`. Do not
repeat its exhausted draft searches as though they were new research.

Validation: read-only review found no actionable defects. The full native
Windows suite completed with exit 0 and the final success marker in
`logs/native-suite-ahci-discovery.log` / `.exit`. Implementation and tests
were unchanged during that run. This does not establish original Link driver
binding, disk discovery or root mounting.

## Original-driver port power-up operation (2026-11-19)

Pinned `downloads/link-libahci.c` lines 651-667 (`ahci_power_up`) unconditionally
writes ICC Active after reading PxCMD, including when CAP.SSS is clear. The
bound virtual profile now accepts that operation. AHCI 1.3.1 section 3.3.7
defines an already-active request as a no-op; during OOB/negotiation, the link
is outside L_IDLE/L_NoCommPower and the ICC write has no effect. The current
PHY has no modeled low-power state to wake from. ICC reads Idle and accepting
this write does not advance time, make a link ready or alter ATA state.

For the existing CAP.SSS=0 / PxCMD.CPD=0 profile, SUD and POD are read-only
one, as required by that same section. Bound reads now reflect them and
writes cannot change them. Generic unbound engine fixtures remain unchanged.
Partial, Slumber, DevSleep and other unimplemented requests still stop before
applying ST/FRE changes. This does not implement suspend/resume or power gating.

The PCI test replays the original driver's register expression against an
already-negotiated PHY, while the HBA test covers negotiation, reset-preserved
RO bits and rejected low-power requests. These are source-derived component
tests, not execution of the original guest driver. AHCI 1.3.1 section 10.3.1
also requires a functional device and cleared BSY/DRQ before software starts
the command engine; that guard has not been relaxed to force discovery.

Validation: full native Windows suite exit 0 in
`logs/native-suite-ahci-power-up.log` / `.exit`. A stronger post-review PCI
assertion verifies unsupported ICC cannot set ST; it passed separately in
`logs/ahci-power-up-reviewed.log`, with production implementation unchanged.

## Guest HBA reset request (2026-11-19)

With explicit PHY binding, GHC.HR now requests the existing atomic reset:
all ports lose outstanding host-owned work, interrupt state is cleared,
ATA devices enter held COMRESET, and PHY owners restart. DMA bases,
capability bindings, PCI configuration and committed media are preserved.
Failure to preflight any port rejects the request without partial reset.
The simultaneous IE value is superseded by reset's cleared IE state.

HR remains visible until an explicit `ahci_hba_reset_step` scheduler call
validates ownership and completes the controller phase. Repeated HR=1 is
not a new transition; HR=0 cannot cancel the request. Reads are purely
observational. During this phase, HBA command, PHY and diagnostic work waits;
other MMIO writes and IE programming return unsupported. Unbound component
fixtures still reject HR because their external link lifecycle is incomplete.

After HR clears, timed PHY negotiation, ATA diagnostics and reset-response
delivery proceed independently. Unknown device interrupt policy still stops
explicitly. This follows AHCI 1.3.1 sections 5.2.2.1, 5.3.2.1-2 and 10.4.3:
controller reset completion is distinct from subsequent port initialization.
The future production event loop must schedule completion within the driver's
one-second deadline; these component calls do not prove that timing integration.

Tests exercise public writes, repeated/zero requests, stale completion tokens,
late preflight failure, waiting schedulers, and subsequent negotiated disk I/O.
PCI/MMIO coverage resets pending failed I/O and verifies preserved DMA bases,
PCI command state, guest RAM and previously written disk sectors. VS/CAP2,
PxSCTL reset, complete IDENTIFY and production AHCI attachment remain pending.
No original Link driver binding, disk discovery or root mounting is claimed.

Validation: full native Windows suite exit 0 in `logs/native-suite-ahci-hr.log`
and `.exit`. Post-review assertions for pending IE, stale receiver ownership
and late public-HR rejection passed separately in `logs/ahci-hr-reviewed.log`
without production changes.

## Bound PHY connection events (2026-11-19)

The bound HBA now derives CAP and PxSSTS from its virtual Gen1 profile and
digital PHY. Original Link `ahci_save_initial_config` also reads HOST_VERSION,
and `ahci_reset_controller` requests/polls HOST_RESET; at this earlier step
both interfaces remained unsupported. Returning a version or clearing HR alone
would not establish the complete discovery/reset contract.

The next implemented connection is AHCI 1.3.1 sections 5.3.2.4 and 7.3:
qualified COMINIT changes PxTFD.STS to FFh (one of the two permitted values),
sets PxSERR.DIAG.X and its directly reflected PxIS.PCS; negotiated PhyRdy
sets PxSERR.DIAG.N and PxIS.PRCS. The existing interrupt owner latches enabled
causes at global IS. Bound PxSERR DWORD accesses expose these events; writes
clear selected bits. PxIS writes cannot clear PCS/PRCS, and clearing PxSERR
does not clear the independent global IS latch. Register reads advance no
state. Controller-register reset clears these event latches together with
the existing port and interrupt reset state.

This implements events from the currently supported explicit reset exchange.
Unsolicited COMINIT, general hotplug, link-loss recovery, other SError event
producers and a production controller event loop remain unfinished. No error
event is generated merely to make a driver proceed. PHY retry rejection
preserves HBA event state as well as PHY, ATA and receiver state. The original
Link CPU prerequisite and missing AHCI attachment still prevent collecting
original-driver transactions; no L1/L2/L3 result is claimed.

Validation: full native Windows suite exit 0 in
`logs/native-suite-ahci-link-events.log` / `.exit`; stronger post-review
global-latch assertions passed separately in `logs/ahci-link-events-reviewed.log`
with production implementation unchanged.

## Partial PCI adapter (2026-11-19)

`ahci_pci` connects the internal register router to a relocatable 32-bit,
non-prefetchable BAR5. PCI command memory-enable controls address decoding;
bus-master enable controls DMA independently. Interrupt disable masks the pin
without clearing causes. Disabled/outside BAR accesses return NO_DECODE for the
bus owner to handle, rather than a successful invented register value.

Clearing bus mastering performs the equivalent of clearing ST on every port.
The serialized adapter preflights all port stops on copies before committing;
unsupported active work rejects the command write without partially stopping
other ports. Receive enable, interrupt causes and device state are preserved.
This follows [Intel AHCI 1.3.1](https://www.intel.com/content/dam/www/public/us/en/documents/technical-specifications/serial-ata-ahci-spec-rev1-3-1.pdf)
sections 2.1.2 and 2.1.11. It does not model asynchronous transaction draining.

Only byte/word command and byte/word/DWORD BAR accesses are implemented. Other
configuration fields, including identity, Status and capability registers,
remain unsupported. This is an AHCI-only internal subset, not a complete HM75
function or attachment to the Windows PCI bus. Bus collision ownership remains
external. The focused test exercises real backend reads through relocated MMIO,
independent decode/DMA gates, pin masking and atomic multi-port stop rejection.
The original Link kernel still stops before storage discovery; L1/L2/L3 remain
unachieved. Validation logs: `logs/native-suite-ahci-pci.log` and `.exit`.

## Global register routing (2026-11-19)

`ahci_hba` routes port-relative accesses through the AHCI register-bank layout
and owns the global interrupt-enable gate. IS and PI share the existing
interrupt owner's state; global acknowledgment retains/reasserts latches while
enabled port causes remain. PCI interrupt disable independently gates the pin
level. Reads do not execute commands or synchronize previously unreported source
events; event producers must synchronize first, as required by the IRQ contract.

This internal subset is explicitly AHCI-only: AE reads one and ignores writes,
MRSM reads zero in pin mode, and IE is writable. HR requests reject the entire
write without changing IE. CAP, VS, CAP2, other unsupported global registers,
unimplemented port banks and unsupported access widths return explicit stops.
No complete capability profile or physical HM75 identity is implied. A future
PCI function must decode BAR/memory-enable before calling this offset router.
Normative references: AHCI 1.3.1 sections 3.1.2–4 and 3.3.

Initialization validates each implemented port's interrupt/source binding,
distinct device/engine state, and consistent slot counts and address widths.
The integration test routes real backend reads on ports 0 and 31 and exercises
independent completion causes, acknowledgment ordering, late global enable,
PCI pin masking, link/BME gates and atomic unsupported reset handling. The
initial test failed to link because the router implementation was absent.

This still requires coherent capability/version reporting, HBA reset,
PHY/COMRESET, discovery/IDENTIFY, a controller event loop and PCI attachment.

Validation: focused native test and full Windows suite passed exit 0
(`logs/native-suite-ahci-hba.log` and `.exit`). Read-only review found no
actionable defects. No original Link guest-integration gate is established.

## Engine-owned reset progress (2026-11-19)

After transmitting SRST deassertion, the engine captures device and receiver
generations and owns the pending diagnostic operation. Its scheduler-facing
`ahci_engine_reset_progress` advances one phase per call: real backend
diagnostics, then diagnostic-response FIFO delivery. A completed diagnostic
phase does not imply a passing result. Failed diagnostics retain failed status
and device unavailability through response delivery.

Unknown application interrupt state returns NEEDS_INTERRUPT without consuming
the response. No interrupt policy has been selected to make this path proceed.
Once independently justified state is supplied, receiver acceptance retires
device transmission. BME gates the later receive DMA, not FIFO delivery.
Stale epochs, disabled host/link gates, receive backpressure and invalid inputs
remain explicit outcomes; register reads do not invoke this work. Engine stop
is rejected while diagnostics/response work remains owned, including when a
control header's C flag has already retired its command slot.

The port test now uses the engine service instead of direct diagnostic and
reset-response helper calls. It covers both generations, actual failed backend
diagnostics, unknown policy, PIO backpressure and delivery with DMA disabled,
then actual publication and resumed data I/O. A standalone HBA event loop,
reset interrupt policy, PHY/COMRESET, discovery/IDENTIFY and PCI attachment
remain required before original Link guest integration.

Validation: full native Windows suite passed exit 0
(`logs/native-suite-ahci-reset-progress.log` and `.exit`). Read-only review
found no actionable defects. Added clear-busy deassertion/stop and newer-reset
cancellation tests passed separately after the C-test phase
(`logs/ahci-reset-progress-focused.log` and `.exit`), with implementation
unchanged. These are internal component results, not original-driver evidence.

## Scheduled SRST control delivery (2026-11-19)

The issue owner now decodes a selected command before applying the ATA
ready-device gate. SRST control FISes enter the existing control transport;
ordinary commands remain held while the device is unavailable. Successful
control transmission commits receiver/device state together and rebinds the
issue owner to the receiver generation advanced by SRST assertion. Rejected
control delivery leaves the live queue and device unchanged.

CONTROL_TRANSMITTED is distinct from completed data I/O. In the original Link
driver's R+C assertion / ordinary deassertion sequence, the first transmission
retires its CI bit while the device remains reset-asserted; deassertion retains
command ownership pending the real diagnostic response. No register read runs
diagnostics or fabricates taskfile readiness. Basis: AHCI 1.3.1 sections
5.3.6.1–4 and the pinned `ahci_do_softreset`/`ahci_exec_polled_cmd` source below.

This serialized, non-NCQ path permits control delivery only after the host gates,
taskfile and receiver state establish no outstanding link/DMA operation. It
does not emulate wire collisions, asynchronous SYNC escape or error recovery.
Diagnostic execution and reset-response delivery remain explicit owner calls;
the test supplies an interrupt-state fixture, not a resolved SRST policy.

The port-register integration test submits both FISes, checks generation
rebinding and CI/taskfile phases, publishes a diagnostic response, then performs
another actual backend read. It also checks forbidden control bits, disabled bus
mastering, blocked ordinary commands and refusal to stop active reset work.
The new scheduled assertion test failed before the dispatcher change.

Validation: full Windows suite passed exit 0 in
`logs/native-suite-ahci-srst-schedule.log` and `.exit`. Read-only review found no
actionable defects. The focused test also passed after isolating the blocked
ordinary-command probe in cloned state (`logs/ahci-srst-schedule-focused.log`
and `.exit`); implementation was unchanged during the full suite. This remains
component integration, with original Link L1/L2/L3 unachieved.

## Partial port-register adapter (2026-11-19)

`ahci_port` connects DWORD port-relative CLB/CLBU, FB/FBU, IS/IE, CMD,
TFD/SIG and CI accesses to the shared engine and interrupt owners. The
scheduler calls explicit receive/step operations, which synchronize interrupt
tiers after actual processing; reads never execute a queued command. Binding
validation requires that the selected interrupt port use the engine receiver's
own status word. Unsupported results must stop the future MMIO caller, not
become a successful read returning zero.

Raw base-register writes retain intermediate split addresses while stopped;
activation validates the eventual DMA buffers. Low alignment bits are masked,
and upper halves read zero/ignore writes without S64A. CMD supports ST/FRE and
observed CR/FR/CCS; other requested bits stop explicitly. TFD/SIG are read-only,
CI uses the issue owner's W1S behavior, and IS/IE use the interrupt owner's
masks. Basis: AHCI 1.3.1 sections 3.3.1–4, 3.3.5–8, 3.3.9 and 3.3.14.

The focused test drives register programming, engine activation, a real
file-backed read, DMA completion and interrupt acknowledgment. It also checks
invalid accesses, temporarily unmapped split addresses, read-only fields,
32-bit addressing, disabled bus mastering, stale owners and forbidden buffer
relocation. The initial link failed for the absent adapter implementation.

This is still an internal partial register interface, not a PCI-visible HBA or
a coherent physical Link controller profile. SSTS/SCTL/SError, resets,
discovery/IDENTIFY, global HBA registers and PCI interrupt routing remain
required. The original Link CPU initialization blocker is independent.

Validation: full native Windows suite passed exit 0
(`logs/native-suite-ahci-port.log` and `.exit`). Read-only review found no
blocking defect. Added slot-31, mismatched source binding, running upper-address
write and unsupported IDENTIFY tests passed separately after the suite's C-test
phase (`logs/ahci-port-reviewed.log` and `.exit`); implementation was unchanged.
No Link driver binding, disk discovery or root mount is demonstrated.

## Integrated DMA-read dispatcher (2026-11-19)

`ahci_dma_read` now connects command-list/FIS/PRDT decoding, the ready ATA
device's actual backend read, D2H completion, PRDBC/PxCI bookkeeping and port
interrupt causes. This is a synchronous internal integration path; no PCI/MMIO
attachment, command scheduler or original Link driver execution is claimed.
Its caller must establish ST/FRE, an active link and PCI bus mastering first.

The supported command is ordinary READ DMA EXT with nIEN clear. Other commands,
unsupported flags/control transitions and internal/backend failures return an
explicit stop result; they do not generate a successful completion or invented
ATA error mapping. The dispatcher validates command and completion storage,
rejects aliased metadata/data destinations, and checks both device and receiver
generations before I/O. Command completion is published only after successful
data movement. The existing interrupt owner then synchronizes its global latch
and line from the updated port causes.

The virtual disk success FIS uses DRDY with cleared error/status-failure bits,
and zeros reserved normal-output fields per ACS-3 7.22.4/table 211. This is a
virtual-disk response policy, not an observed physical SanDisk register dump.
SATA 3.0 section 10.3.5 defines the D2H format and distinguishes its I bit from
nIEN. AHCI 1.3.1 sections 5.3.8, 5.3.11 and 5.4.2 supply completion and PRD
interrupt requirements. The implementation aggregates causes during the
serialized operation; it does not model SATA wire timing or CRC faults.

### Addressed LBA outside the virtual disk

For a well-formed DMA or PIO data request whose LBA/count lies outside the
attached disk's sector range, the model now publishes a real taskfile error:
the D2H FIS reports `DRDY|ERR`, error `IDNF`, and the port sets TFES while
leaving the failed command active for normal AHCI recovery. The range check
happens before data transfer, so guest buffers and backing media are unchanged.
Legacy PIO SECTORS/MULTIPLE reads and writes also report IDNF when their
decoded range crosses the 28-bit address limit, including zero count's
256-sector expansion. Completion and PRDT validation precede this response:
short payload storage or aliases with completion metadata remain explicit
host-side rejections with guest memory unchanged. `test_ahci_pio28.c` covers
all four opcodes, preserved PRDBC/payload/media, retained CI and TFES, and
these invalid-storage cases. This closes the previous backend-error stop at
the legacy address boundary; it does not classify general backend I/O errors.
The ATA error choice follows T13/2161-D Revision 5 (ACS-3) sections 6.3.2–6.3.5:
an out-of-range user address may report IDNF with ABRT clear, and the status
ERROR bit follows the reported error field. The corresponding `ATA_DRDY`,
`ATA_ERR`, and `ATA_IDNF` bit definitions are also present in the pinned Link
kernel source ([`include/linux/ata.h` at
`4e8877d9fb53d62ccb8f1be73f3d11452f6fb495`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/4e8877d9fb53d62ccb8f1be73f3d11452f6fb495/include/linux/ata.h)).
The standard is listed in the [T13 documents index](https://www.t13.org/documents)
and available as a [T13/2161-D Revision 5 copy](https://people.freebsd.org/~imp/asiabsdcon2015/works/d2161r5-ATAATAPI_Command_Set_-_3.pdf).
Other storage-backend, DMA, and malformed-command failures retain their
existing explicit stop behavior; this does not invent ATA errors for host
failures or establish guest-driver integration.

Focused coverage in `tests/test_ahci_dma_read.c` exercises out-of-capacity
DMA and PIO reads and a high-LBA DMA request, checking the D2H error FIS, TFES,
retained CI state, and unchanged transfer memory. These focused tests passed.
The full native Windows suite also passed on 2026-12-03 via
`powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-windows.ps1`.
That regression result does not demonstrate original Link driver discovery or
disk enumeration.

The new integration test uses a real temporary backend and guest-memory command
structures. It validates scattered data, untouched PRDT tail bytes, all 20 D2H
bytes, full PRDBC overwrite, preservation of unrelated CI slots, and delivery
through the existing interrupt tiers. IOC cases distinguish a completed first
descriptor, a partially consumed last descriptor, an exactly completed last
descriptor, and no IOC. Stale work, invalid/aliased destinations, unsupported
commands/control, pending reception, range failure and actual backend-read
failure leave receiver and guest memory unchanged in the covered cases.

The full native Windows suite passed exit 0 on 2026-11-19, recorded in
`logs/native-suite-ahci-dma-read.log` and `.exit`. Review found no implementation
defects and requested stronger IOC/FIS assertions. The expanded test was run
separately after the suite's C-test phase and passed, recorded in
`logs/ahci-dma-read-focused.log` and `.exit`; dispatcher source did not change
during the suite. Discovery, reset/engine ownership, IDENTIFY, normal ATA
error mapping and PCI/MMIO integration remain unfinished. L1/L2/L3 are unchanged.

## Internal issue owner

`ahci_issue` binds the DMA-read dispatcher to a shared PxCI word and bounded
round-robin selection. AHCI 1.3.1 sections 3.3.14, 5.3.2.3 and 5.3.2.12 define
the write-one-set behavior, stopped-port cursor, and selection order. Queue
writes do not fetch memory or execute commands. One step processes at most one
command; repeated writes to an already queued bit do not duplicate it. Bounds
cover one through 32 slots, including bit 31.

The future register/engine owner must supply actual AE/ST/FRE, link and PCI
bus-master state. Missing execution gates, busy/DRQ state, pending reception,
active slot or unavailable ATA device defer work without guest-memory changes.
Unsupported commands stop with CI intact and the selected slot in the returned
diagnostic result. They are not repeatedly polled to manufacture completion.

On an ST falling edge, the engine owner must explicitly call the quiescent-stop
operation after establishing that active work has drained. This clears CI,
clears the current command slot, resets the selection cursor, and advances the receiver generation. It preserves
the device, taskfile, signature, interrupt causes and base addresses. A false
ST execution gate alone does not perform the stop transition. Active receive
work and generation overflow reject the stop; CR/FR and asynchronous drain
behavior remain unimplemented. External receiver reset makes the binding stale.

The integration test queues distinct file-backed reads, verifies round-robin
fairness and wraparound, exercises all execution gates and one/32-slot bounds,
and checks stale bindings and stop preservation. This remains internal
integration, not a guest-visible AHCI controller. Focused tests and the full
native Windows suite passed on 2026-11-19, exit 0, recorded in
`logs/native-suite-ahci-issue.log` and `.exit`. Static review found no correctness
defects. No new original-kernel storage milestone is established.

Follow-up inspection of AHCI 1.3.1 section 5.3.2.10 found a missing stop effect:
PxCMD.CCS must clear. The first implementation retained `current_slot`, and its
stop test happened to follow slot 0. A new assertion completing slot 31 before
stopping failed on that implementation; clearing `current_slot` makes it pass.
The correction passed the full native Windows suite on 2026-11-19 with exit 0;
see `logs/native-suite-ahci-stop-ccs.log` and `.exit`.

For the forthcoming engine owner, sections 10.3.1–10.3.2 distinguish command
processing from FIS reception. FRE cannot clear while ST or CR remains set;
FB relocation requires both FRE and FR clear. Disabling FIS DMA retains received
FISes in the internal FIFO, rather than discarding them. Starting command DMA
requires FRE, a valid command-list base, and a ready device. Register reads must
observe these states, not manufacture drain completion. Existing issue gates
and the quiescent-stop helper do not themselves implement those engines.

## Synchronous engine ownership

`ahci_engine` now owns command and receive enable/running state around the issue
and D2H paths. Only synchronous non-NCQ operation is implemented: validated
enabling makes the corresponding processing path operational immediately, and
a quiescent stop completes immediately. Stops with active command/FIS/PIO work
remain explicit unsupported results, with no fabricated drain or cleared flags.
This is not asynchronous CR/FR timing, hotplug, reset, or full PxCMD emulation.

The state-view function is pure. FIS ingress enqueues actual supplied device
bytes; an explicit service call publishes them only with receive processing,
AHCI mode and PCI bus mastering enabled. A stopped-port FIFO survives disabling
receive DMA and moving its base. The next service copies it to the new buffer.
The command base cannot move while the command engine is active; the FIS base
cannot move while receive DMA is enabled. Configuration helpers validate ranges
and alignment but do not implement raw MMIO width/reserved-bit behavior.

The owner derives issue gates from its own enabled/running state and the external
AHCI/link/PCI state. Actual disk I/O still goes through the existing dispatcher.
The external interrupt owner must sync after either FIS publication or command
completion. Device readiness is supplied by the ATA lifecycle, never inferred
from a convenient register read.

Tests cover retained FIFO data, pure polling, FIFO-full rejection, relocation,
invalid start/control requests, active-work stop rejection, disabled DMA,
stale bindings, and a queued file-backed read. The full native Windows suite
passed exit 0 on 2026-11-19 (`logs/native-suite-ahci-engine.log` and `.exit`).
Review found no blocking defects. Additional wrapper tests requested during
review passed separately after the suite's C-test phase, without implementation
changes: disabled AHCI mode, 32-bit effective addressing, overlap rejection and
PIO-active stop refusal (`logs/ahci-engine-reviewed.log` and `.exit`).
PCI/MMIO attachment and original Link disk discovery remain unimplemented.

## Pinned evidence

The Link kernel source is pinned to
`4e8877d9fb53d62ccb8f1be73f3d11452f6fb495`; recovery-image/build provenance is
recorded in `link-profile-feasibility.md`. References below identify functions
in that revision, rather than current upstream behavior.
All four local files were compared byte-for-byte against fresh Gitiles responses
for this commit on 2026-11-18; all matched.

| Source | Local SHA-256 |
| --- | --- |
| [drivers/ata/libahci.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/4e8877d9fb53d62ccb8f1be73f3d11452f6fb495/drivers/ata/libahci.c) | `ca321ecf158424510c39ec3e06ec7032e8f6893bc222d357b24af1426d35bf22` |
| [drivers/ata/ahci.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/4e8877d9fb53d62ccb8f1be73f3d11452f6fb495/drivers/ata/ahci.h) | `61f61457aa9e58f59ebbbfc5ba24aadc1bdd66916e3b0c246950a0aebce07b6f` |
| [drivers/ata/libata-core.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/4e8877d9fb53d62ccb8f1be73f3d11452f6fb495/drivers/ata/libata-core.c) | `3a4adacfad3dafc34061afaa3d7c9f717077b47c9a63745da08e1f7ae6487247` |
| [include/linux/ata.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/4e8877d9fb53d62ccb8f1be73f3d11452f6fb495/include/linux/ata.h) | `240ffdc1724861b2b9b27f5bb838fc936d3ae117c1537b9b54a943575d8c512a` |

## Driver-visible lifecycle

These are source call paths, not a claim that every conditional branch executes
on a particular physical Link controller.

| Driver function | Observable dependency | Required implementation/test |
| --- | --- | --- |
| `ahci_reset_controller` | Enables AHCI, sets HR, polls up to 1000 ms, enables AHCI again, restores initial configuration | Reset completion must follow reset work; register reads must not themselves manufacture completion |
| `ahci_stop_engine` | Clears ST, polls CR for up to 500 ms | Separate requested state from outstanding engine activity |
| `ahci_stop_fis_rx` | Clears FRE, polls FR for up to 1000 ms | Drain accepted FIS publication before permitting buffer relocation |
| `ahci_start_fis_rx` | Programs command-list and received-FIS addresses, conditionally their upper halves, then sets FRE | Honor addressing capability consistently with PRDT decoding |
| `ahci_kick_engine` | Stops engine; if BSY/DRQ remain, uses CLO only when advertised; restarts engine | Do not advertise CLO without its actual state transition |
| `ahci_hardreset` | Writes a busy sentinel into received D2H storage, performs link reset, restarts engine; online result requests further reset handling | Reset must update actual link/taskfile/signature state and FIS storage as applicable |
| `ahci_do_softreset` | Sends two control FISes in slot 0; first asserts SRST with command-header reset/clear-busy flags, second deasserts it | Distinguish a control FIS from an ATA command; command byte alone is insufficient |

The first software-reset FIS is polled through PxCI. The second is issued without
the same completion wait; readiness is subsequently checked through taskfile
status. The code comments call these D2H FISes, but `ata_tf_to_fis` constructs the
host-to-device register FIS. Follow the constructed bytes, not that comment.

## Discovery is not a DMA EXT read

`ata_dev_read_id` selects IDENTIFY DEVICE for an ATA disk, uses `ATA_PROT_PIO`,
and requests polling. Aborting IDENTIFY may cause fallback to the ATAPI variant;
aborting both can be interpreted as no device. Returning unsupported is honest
for the current executor, but is not a usable discovery implementation.

`ahci_qc_prep` generates a five-dword command FIS, fills PRDT entries for mapped
data, and encodes direction in the command header. AHCI PIO transfers therefore
still require guest-memory data movement; a legacy port-I/O-only implementation
would not satisfy this path.

`ahci_qc_fill_rtf` reads successful PIO input results from received-FIS offset
`0x20`, taking final status from byte 15 of that PIO Setup FIS. Other results use
the D2H Register FIS at offset `0x40`. Writing only a D2H success FIS for every
command would leave IDENTIFY consuming the wrong status location.

`ata_dev_set_xfermode` may issue SET FEATURES / transfer mode as a non-data
command, depending on IORDY and selected mode. `ata_dev_set_feature` also sends
feature-dependent non-data requests. IDENTIFY capability bits must describe
implemented state and commands; they are not merely labels for passing probe.
The precise disk identity and all advertised IDENTIFY words remain undecided.

## Submission and completion

`ahci_qc_issue` writes the command-slot bit to PxCI. NCQ additionally writes
PxSACT; supporting ordinary commands does not establish NCQ support.
`ahci_port_intr` acknowledges port causes and examines command activity.
`ahci_interrupt` services ports before acknowledging the global interrupt latch.
The driver explicitly relies on the latch remaining asserted while port causes
are pending. Clearing one port must not clear another port's event.

Implementation order: validate command and all DMA destinations; perform the
operation; publish protocol-specific data/status; update completion bookkeeping;
deliver any enabled interrupt. Error completion requires its own documented
ATA/HBA mapping, not conversion of every internal executor error into success.
This ordering is a project design requirement; normative state-machine details
must be checked before implementing individual transitions.

## Normative reset boundaries

[Intel AHCI 1.3.1](https://www.intel.com/content/dam/www/public/us/en/documents/technical-specifications/serial-ata-ahci-spec-rev1-3-1.pdf),
sections 3.1.2, 10.3 and 10.4.3: HR clears after reset; writing zero cannot cancel
it. HBA reset preserves command-list/FIS base addresses, hardware-initialized
port fields, configuration space and unaffected globals. AE depends on SAM:
AHCI-only hardware keeps AE read-only and set. Start requires FRE, valid command
storage and a ready device. Buffer relocation requires the corresponding engine
to stop. Non-staggered HBA reset invokes COMRESET. These rules must not be reduced
to zeroing the controller structure or echoing ST/FRE into CR/FR.

## Next implementation acceptance

1. Separate power-on, HBA reset, link reset and ATA software reset. Preserve the
   specified domains; reject stale work after reset without issuing DMA or IRQ.
2. Test stopped, starting, running and draining engines with pending transfers.
   Starting an engine must enable real command/FIS processing.
3. Test software-reset control FIS assertion/deassertion and signature readiness.
4. Implement IDENTIFY data and PIO completion together, then transfer-mode state
   and DMA/non-data completion. Test the exact received-FIS bytes consumed above.
5. Test IRQ masking, acknowledgement order, overlapping port events and failed
   transfers. Verify guest-RAM and disk effects, not only register values.

Still open: complete writable/reserved masks and error mapping, PHY/device
timing, disk IDENTIFY contract, complete PCI configuration profile and attachment. This
document narrows implementation requirements; it does not close those gaps.

Follow-up hardware evidence: `docs/link-pci-evidence.json` records a published
coreboot board-test log identifying Link's SATA function as `8086:1e03` at
`00:1f.2`. This resolves the absence of any direct board observation for that ID,
but its replacement firmware and incomplete register inventory do not establish
the selected Google firmware's complete controller state.

## Chipset configuration is separate from generic AHCI

[Intel 326776-003](https://www.intel.com/content/dam/www/public/us/en/documents/datasheets/7-series-chipset-pch-datasheet.pdf),
sections 14.1.17-18 and 14.1.34-35: subsystem IDs are BIOS-programmed;
MAP selects operating mode and affects device identity. PCS at `0x92` controls
port enables and detected-presence state, survives FLR, and is not an ordinary
scratch register. Disabling a port clears its presence indication; surprise
removal does not. Port enables take precedence over SUD, subject to SKU and
configuration restrictions. These are manufacturer rules, not observed Link
register values.

The pinned original driver's `ahci_pci_reset_controller` reads PCS after AHCI
reset and ORs in its saved port map when needed. Our future attachment must let
that write change real port behavior; returning the requested bits alone would
not implement the dependency. Candidate tests should separately exercise BIOS
configuration, enabled-but-empty ports, discovery, disable, removal and FLR.
Do not infer presence directly from a file-backed disk being allocated.

Use the HM75 interpretation in `link-pci-evidence.json` for SKU selection. The
manufacturer tables were available through browser extraction; native downloads
returned 403. No local PDF hash or visual table check is claimed, and no register
model was added in this research pass.

### PCS component implementation

`pch_sata_ports` now models a decoded PCS word for a fixed, explicitly supplied
AHCI-mode port configuration. Its enable mask, current presence observation and
latched presence are distinct. Reads do not perform detection. Only a current
event from the future link owner can record presence. Disable transitions clear
presence and advance per-port cancellation tokens; re-enabling cannot accept an
old callback. An unchanged enable write preserves the token and presence latch.

This component does not determine the board's permitted enable mask from its
disk image or from AHCI PI. The owner must derive that configuration from the
selected SKU and programmed mode. There is no runtime mode-switching interface.
The helper's power reset is limited to this substate, not a whole PCH reset.
It must not be used for FLR, AHCI HR or ATA SRST.

The owner must gate scheduled work on the current enable token and independently
check PHY/ATA readiness. The helper does not cancel an existing engine's DMA by
itself. ORM requests remain explicitly unsupported until OOB retry is modeled.
PCI access widths/dispatch, link negotiation, engine integration and original
guest discovery are still absent; this is component evidence only.

Validation: the full native Windows suite exited successfully on 2026-11-18,
including the PCS tests and existing guest regressions. The run is preserved in
`logs/native-suite-pch-sata-ports.log`. Review found no blocking component issue;
separate invalid-configuration and repeated-initialization tests were added.
No Link guest boot, PCI attachment or firmware handoff is demonstrated.

### Interrupt tiers connected to D2H component state

The internal `ahci_interrupt` model borrows each port's sole status word, so the
D2H receiver and acknowledgment path do not maintain competing PxIS copies.
The controller owner must synchronize after source changes, before exposing
registers or delivering the line. Bindings must remain stable and serialized.

Normative basis: [AHCI 1.3.1](https://www.intel.com/content/dam/www/public/us/en/documents/technical-specifications/serial-ata-ahci-spec-rev1-3-1.pdf),
sections 3.1.3, 3.3.5–6 and 10.7.1–10.7.2.1. Enabled port causes latch global
status. Clearing port causes does not clear that latch; clearing global status
while an enabled cause remains reasserts it. GHC.IE and PCI interrupt disable
gate pin output. PxIS writes do not clear PRCS, PCS or UFS; their SError owners
must clear them. Optional enable bits depend on the selected port capabilities.

Tests exercise real D2H publication into guest RAM, including a DMA fault before
publication and a taskfile error that retains command activity. They also cover
masked pending causes, late enable, simultaneous ports, the highest port index,
acknowledgment order, RO/reserved bits and duplicate binding rejection.
Acknowledging an interrupt does not clear the receiver's fatal error state.

This is pin-mode interrupt component integration only. MSI, CCC, SError event
producers, controller reset, PCI/MMIO dispatch and IOAPIC routing remain open.
No new device is attached to either guest profile.

Validation on 2026-11-18: focused native C tests passed, followed by the full
Windows suite (exit 0), recorded in `logs/native-suite-ahci-interrupt.log`.
This preserves existing Gumboz regressions and does not establish Link guest
integration. The initial test failed for the absent interrupt header before
implementation; final tests include DMA failure and taskfile-error publication.

### PIO input transport component

`ahci_pio` shares command/taskfile and interrupt state with the D2H receiver.
Setup writes the original PIO FIS to received-FIS offset `0x20`, records the
initial status, and retains command ownership. A separate data operation copies
the device payload through the command's PRDT, applies E_Status, and retires the
slot only when BSY and DRQ are clear. IOC boundaries and the setup I bit produce
their distinct causes. No D2H success FIS is substituted for PIO completion.
Basis: AHCI 1.3.1 sections 5.3.9 and 5.3.11; SATA 3.0 section 10.3.10 (local
source and hash in `ata-reset-source-inventory.json`).

The supported subset is direct-attached, nonqueued PIO input with one complete
even-sized data FIS per setup, up to 8192 bytes, and non-error setup/end status.
Multiple setup/data pairs may serve the same command. Other cases stop explicitly.
The owner must supply running engines, stable configuration, link-validated data
and an immutable PRDT; synchronize interrupt tiers after publication. Engine stop
or reset invalidates shared receive ownership before memory reuse. A pending PIO
transfer blocks D2H reception and software-reset transmission until invalidated.

Tests cover a 512-byte scatter transfer, polling, two-block completion, descriptor
interrupt boundaries, stale reset events, invalid late destinations and buffer
aliasing. Payload bytes are test patterns, not a fabricated IDENTIFY response.
This implements transport only: disk IDENTIFY contents, command dispatch, PHY,
complete error handling and PCI attachment remain required for Link discovery.

Validation on 2026-11-18: focused PIO tests and the full native Windows suite
passed (exit 0; `logs/native-suite-ahci-pio.log`). Read-only review found no
blocking defect under the documented owner contract; added coverage includes
multi-block completion, late invalid DMA and malformed setup fields. No Link
guest compatibility claim follows from these component results.

### Synthetic WHP guest attachment

`tests/test_whp_ahci.c` runs actual 32-bit guest instructions against the
shared PCI adapter, HBA, port engine and file-backed SATA device. Its small
test-only CF8/CFC router selects 00:1f.2 for the implemented command/BAR fields;
it supplies no PCI identity and does not implement device enumeration. An
unmapped ABAR produces WHP memory exits serviced by the Windows instruction
emulator callbacks. Guest RAM is the same mapping used by the AHCI DMA model.

The guest programs BAR5 and MSE, writes its command header, READ DMA EXT FIS
and PRDT into RAM, starts the engines, and queues an LBA-1 sector read. With
BME disabled, guest loads confirm CI remains set, payload is unchanged, and
PRDBC retains its sentinel. A guest OUT enabling BME allows the scheduler to
perform the real backend read. Subsequent guest loads observe CI retirement,
DHRS/DPS causes, global interrupt status and the first/last payload DWORDs.
The host additionally checks all 512 payload bytes, PRDBC and the received FIS.
Guest W1C acknowledgments clear the pending interrupt state.

A second fresh partition supplies a PRD starting just beyond guest RAM. It must
stop specifically with `AHCI_ISSUE_STOP`, slot zero and
`AHCI_DMA_READ_REJECTED`, without DMA or a completion FIS. Independent review
identified the need for that exact failure check; a generic stopped result
could otherwise accept an unrelated failure.

The ready-device fixture explicitly runs backend diagnostics and accepts the
reset result before guest execution. It does not establish power-on, COMRESET,
SRST transport, IDENTIFY, or original-kernel binding. In these first two cases,
the controller interrupt line is observed by the host without CPU delivery.
The third case below adds synthetic CPU delivery. The production Windows executable still
does not attach this controller. Link L1/L2/L3 remain unachieved.

The test is compiled and run with a 15-second process deadline by
`scripts/test-windows.ps1`. This is a synthetic guest integration check of the
existing model, not a new ATA implementation or an original Link boot claim.

Validation: both focused cases passed, followed by the full native Windows
suite with exit 0 (`logs/native-suite-whp-ahci.log` and `.exit`). The tightened
rejection assertion was saved before the suite compiled this test and was
included in that successful run. Existing original-image regressions remain
enabled. No production device semantics or original guest files changed.

### Synthetic AHCI interrupt delivery

The third WHP case connects the controller level to IRQ6 of the existing
`legacy` PIC model. IRQ6 is explicitly a test wiring choice, not a discovered
Link route. The guest programs PIC vectors/masks and the ELCR level bit, and
uses an interrupt gate for vector 26h. The host fixture supplies valid GDT,
IDT and stack storage, while actual guest instructions run the handler.

The first completed DMA request remains pending with IF clear. The test
requires an actual blocked injection attempt and a guest-observed handler
count of zero. The guest masks IRQ6 before STI, observes zero again with IF
enabled, then unmasks the pending input. The handler reads AHCI interrupt
causes, acknowledges PxIS/global IS, sends PIC EOI and executes IRETD. A second
guest command delivers a second interrupt. Exact handler counts (one, then
two), captured DHRS/DPS/global causes, deasserted line, empty PIC ISR, no pending
PIC request and restored guest stack are checked.

Delivery uses the same pending external-interrupt API and IF/shadow/queued-event
guards as `windows.c`. The WHP
[local-APIC partition mode](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvpartitionpropertydatatypes)
is enabled as in that backend. Without it, the initial experiment returned an
invalid-VP-register exit immediately after injection. With it, the final guest
HLT can remain inside WHP; a checked guest OUT at a known terminal RIP now marks
test completion. The existing two non-IRQ cases retain their HLT checks.

Read-only review found no actionable issue. This test does not exercise
interrupt-window notifications, halted-VP wakeup, IOAPIC/MSI routing, or the
production executable's AHCI attachment. No original kernel or guest firmware
has been modified or newly demonstrated by this synthetic case.

Validation: all three focused cases passed, followed by the full native
Windows suite with exit 0 in `logs/native-suite-whp-ahci-irq.log` and `.exit`.
The IRQ case recorded two actual completed reads and two injected interrupts;
guest handler counts and acknowledgment checks passed. Existing original-image
regressions remained enabled. This result does not cross Link L1/L2/L3.

### Internal controller-reset register phase

`ahci_hba_reset_registers` applies the modeled register portion of HBA reset
atomically across implemented ports. The basis is AHCI 1.3.1 sections 3.3.8–9,
5.2.2.1 and [10.4.3](https://www.intel.com/content/dam/www/public/us/en/documents/technical-specifications/serial-ata-ahci-spec-rev1-3-1.pdf).
CLB/CLBU/FB/FBU and capability bindings survive. Engines, queues, receive/PIO
work, reset-response ownership and interrupt state are cleared. TFD becomes
7Fh and SIG becomes FFFFFFFFh; neither is a ready-device claim. The existing
AHCI-only subset retains read-only AE=1.

Every receiver generation advances before reuse. Private copies preflight all
ports, so a late generation overflow causes no partial reset. Guest RAM and
ATA device state are untouched; previously committed media changes are not
rolled back. The API requires the existing serialized, synchronous owner.

This is not COMRESET or a completed HBA reset. The future link owner must
perform the required device/link lifecycle. Guest GHC.HR writes still return
unsupported, and register reads cannot fabricate reset completion. The helper
is not attached to the production backend.

Tests cancel queued commands, an accepted receive FIFO, PIO/reset work, and
real completion interrupt causes on ports 0 and 31. They verify preserved
bases, stale-event rejection, repeated reset and atomic overflow failure.

Validation: the initial test failed to compile before the reset API existed.
The implementation passed the full native Windows suite with exit 0
(`logs/native-suite-ahci-reset-registers.log` and `.exit`). Review then
strengthened the test to produce real interrupt causes before reset; that
test-only refinement passed in `logs/ahci-reset-registers-reviewed.log` with
exit 0. The suite had already compiled the earlier test, so the stronger
assertions are supported by the focused run, not a second full-suite run.
Production implementation did not change during verification. No implementation
defects were reported within this internal-phase scope.

### Coordinated internal controller/device reset

`ahci_hba_comreset_begin` now composes the register phase with device COMRESET
assertion. Device copies and all receiver generations are preflighted before
live state changes. An overflow at a later port leaves earlier ports intact.
This follows the non-staggered reset relationship described above; it is an
internal owner operation, not a standalone port reset or a completed GHC.HR.

The engine captures both device and receiver generations. Release requires
both current tokens, and a duplicate release fails. Hardware diagnostics and
the resulting status FIS progress while ST remains clear; SRST keeps its
existing running-engine path. FRE and BME still govern receive-buffer DMA.
Tests exercise ports 0 and 31, held-reset and link gating, stale releases,
both overflow paths, failed backend diagnostics, deferred publication and a
real disk read after successful reset. Failed diagnostics leave the device
unavailable. The response I bit is an explicit test input, not an inferred
hardware policy.

PHY/OOB timing, COMINIT, negotiated link state and reset interrupt policy remain
unfinished. GHC.HR and PxSCTL reset are still unsupported; this helper is not
attached to production WHP execution. This does not establish Link L1/L2/L3.

Validation: the missing-API test initially failed to compile; the implemented
focused test passed. Independent read-only review found no correctness issues.
The full native Windows suite then passed with exit 0, recorded in
`logs/native-suite-ahci-comreset-owner.log` and `.exit`. A subsequent test-comment
correction changes no executable behavior.

### Link PCI class-code observation

The published Link board-status log records SATA function `00:1f.2` as class
`010601` (base class 01h, subclass 06h, programming interface 01h). The narrow
`link_ahci_profile` returns those observed bytes for naturally aligned reads
wholly within PCI config offsets 09h–0Bh. Writes to those class bytes are
read-only and leave the observed values unchanged.

This does not resolve config byte 08h (revision ID). Reads that include that
byte, including the usual DWORD at offset 08h, still stop unsupported. The
board log has no revision field; Intel's `04h` value applies to the C1 stepping
table and is not treated as the observed Link revision. Consequently this
small config-space addition is component evidence only; it does not claim that
Linux PCI enumeration or Link AHCI discovery now succeeds.

Evidence: [pinned Link board-status capture](link-pci-evidence.json), with the
original public log in the coreboot board-status repository at commit
`74c33f8bbe32b465b7383174c278577ecbdeebd3`; Intel's [7 Series/C216 PCH
specification update](https://www.intel.com/content/dam/www/public/us/en/documents/specification-updates/7-series-chipset-pch-spec-update.pdf)
documents the PCI function register map and conditional C1 RID value.
