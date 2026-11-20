# AHCI storage implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Boot the original Link installed kernel and verified root filesystem
through a correctly implemented storage controller on Windows WHP.

**Architecture:** Separate AHCI transport/lifecycle, ATA disk behavior and PCI
attachment. Reuse the existing guest-memory and disk access infrastructure after
auditing its bounds and readonly guarantees. Keep Gumboz's NVMe path intact.

**Tech stack:** C17, native Windows WHP, existing C and Python test harnesses.

**Spec:** `docs/link-profile-feasibility.md`; Intel AHCI 1.3.1 and pinned Link
kernel `4e8877d9fb53d62ccb8f1be73f3d11452f6fb495`, drivers/ata.

## Constraints and source status

Original guest software remains unchanged. No success response without the
corresponding state transition or completed transfer. Unknown hardware behavior
remains explicit. A published Link board-test log now records SATA `8086:1e03`;
the complete PCI/capability profile is still not established. Do not attach a
guessed Intel chipset profile. Generic controller component
tests are not Link compatibility evidence.

Intel's specification was accessible through the browser PDF reader on
2026-11-18, despite the failed direct filesystem download:
https://www.intel.com/content/dam/www/public/us/en/documents/technical-specifications/serial-ata-ahci-spec-rev1-3-1.pdf

Section 10.4.3 preserves PCI configuration, unaffected global registers, HwInit
fields and command-list/FIS base addresses across HBA reset. HR remains set until
reset completes; writing zero does not cancel it. Non-staggered operation causes
COMRESET. Sections 3.3.7 and 10.3.2 tie engine-running state to actual engine
operation. Preserve these distinctions in tests; clearing every register is wrong.

## Review focus

- Reset with pending DMA must not produce stale writes or successful completion.
- Arithmetic overflow or a bad later PRDT entry must not escape guest memory.
- Disk failures and readonly targets must propagate without false completion.
- Interrupt acknowledgement must preserve unrelated pending causes.
- Source recovery data and existing installed Gumboz disks must remain isolated.

## Task 1: Establish the complete storage contract

- [ ] Read AHCI sections 3–5 and 10 for the implemented subset; record register
  masks, reset domains and completion/error paths with section references.
- [ ] Pin the ATA command definitions used by Link's libata discovery and normal
  disk I/O. Include identify, reset, transfer-mode setup, reads, writes and flush.
- [x] Audit `vmm/src/nvme.c`, `vmm/include/crosvm.h`, PCI dispatch and memory
  helpers for reusable services; avoid coupling the AHCI engine to NVMe commands.
- [ ] Resolve PCI attachment identity separately from transport behavior. If the
  physical Link identity remains unavailable, keep attachment unimplemented and
  state that limit; do not label a synthetic controller as Link hardware.

## Task 2: Controller lifecycle and registers

- [ ] Add failing C tests in `vmm/tests/test_ahci.c` for reset-domain preservation,
  engine transitions, address alignment, invalid widths and unsupported access.
- [ ] Implement `vmm/include/ahci.h` and `vmm/src/ahci.c` with explicit controller
  and per-port state. Separate power-on initialization from HBA/port resets.
- [ ] Test reset while work is pending and verify that no stale operation survives.
- [ ] Add the component test to `vmm/build-windows.ps1`; run it and the full
  `vmm/test-windows.ps1` suite before reporting device compatibility.

## Task 3: ATA disk and DMA command processing

- [x] Implement a reusable validated PRDT snapshot and bounded RAM slice copies.
  This does not decode ATA commands, generate FISes, update PRDBC or signal IRQs.
- [ ] Add `vmm/include/ata_disk.h`, `vmm/src/ata_disk.c` and
  `vmm/tests/test_ata_disk.c`. Test capacity boundaries and actual backend effects.
- [ ] Implement bounded command-table/PRDT parsing and real FIS/status updates.
  Start with supported nonqueued commands; advertise only implemented features.
- [ ] Test multi-descriptor transfers, a malformed final descriptor, zero/maximum
  encoded counts, address overflow, readonly rejection, backend failure and flush.
- [ ] Add interrupt tests covering masks, acknowledgements and simultaneous causes.
- [ ] Run all new tests and the required full Windows regression suite.

## Task 4: PCI/WHP integration and original guest acceptance

- [ ] Add an explicitly selected attachment with documented identity/capabilities,
  ABAR relocation, memory/bus-master gating and correct interrupt routing.
- [ ] Test BAR probes/relocation and disabled bus mastering with real DMA requests.
- [ ] Create an isolated Link installation target and persistent platform state;
  never repurpose existing Gumboz disks or TPM files.
- [ ] First demonstrate original recovery disk discovery and installation, then
  normal installed kernel selection, original init and successful dm-verity mount.
- [ ] Preserve command lines, image/partition hashes, register failure traces and
  installer logs. Keep diagnostics distinct from authenticated firmware boot.
- [ ] Run the full Windows suite and a separate Link integration test. Completion
  of this plan establishes storage/boot progress only, not a graphical desktop.

## Current execution state

Shared disk access, validated PRDT copies and partial ATA DMA/flush execution are
implemented and regression-tested. Pinned-driver research is recorded in
`docs/link-ahci-boot-contract.md`; controller/discovery work remains open.
No AHCI controller, new guest device, Link installation or Link boot has been
implemented or demonstrated.

### Execution ledger: 2026-11-18

Task 1 memory/backend audit completed:

- `guest_ptr()` in `vmm/src/boot.c` checks address against RAM size before
  subtracting, then checks length against the remaining space. Reuse it for
  bounded guest RAM access; it does not authorize MMIO DMA or disk access.
- `vmm/src/nvme.c` contains private seek/read/write/flush helpers. Windows seek
  and I/O are separate calls and explicitly assume a single vCPU thread owns
  the descriptor. Do not introduce parallel access to those descriptors.
- NVMe's PRP routine validates destination segments before copying. Reuse this
  validation-before-transfer principle, not its NVMe-specific PRP layout, limits,
  or queue-completion semantics.
- `windows.c` currently allocates/maps contiguous 512 MiB guest RAM in normal
  mode. Its PCI disk dispatch calls NVMe-specific functions; AHCI requires a
  distinct attachment and MMIO routing rather than merely changing PCI IDs.
- Recovery and installation disks have separate handles, mappings, IRQs and
  writable policy. Preserve that separation in AHCI integration and reboot.

Ruling: keep hardware identity unresolved — the Debian page titled Chromebook
Pixel 2015 lists third-generation Intel graphics and a 7-series controller,
which conflicts with the page's model label. It does not establish the exact
Link profile. The Arch report examined instead lists Broadwell/Wildcat Point,
so it is a different platform. Neither is grounds to select 8086:1e03 for Link.

Ruling: the reusable disk backend must preserve short-I/O and flush failures,
readonly policy and serialized descriptor ownership — a generic callback
returning success without real transfer would violate the project contract.
The ATA command contract and complete AHCI register/state coverage remain open;
do not mark Task 1 or the controller implementation complete.

Ruling: implement the shared host disk backend before AHCI state-machine work —
it has a complete contract independent of unresolved chipset identity and removes
the need to duplicate NVMe's private host-I/O functions. This is a prerequisite
for Task 3, not completion of the AHCI transport or ATA disk model.

Implemented `vmm/include/disk_backend.h` and `vmm/src/disk_backend.c` with borrowed,
serialized descriptors, capacity/offset validation, readonly enforcement, bounded
OS transfer counts, short-transfer continuation and explicit failure propagation.
Partial read buffers are never published to NVMe guest memory on failure. Writes
still require successful host flush before NVMe completion because the device
does not advertise a volatile write cache. Short/error writes are not atomic;
the backend documents possible partial host side effects rather than promising
rollback. NVMe now calls this backend; AHCI remains unattached.

`test_disk_backend.c` covers actual file reads/writes, readonly and bounds
rejection, truncated-file reads, multi-chunk transfer fidelity, signed-offset
overflow and closed-descriptor failures. It is registered in native Windows and
Makefile test builds. The focused backend and NVMe tests passed. The full
`powershell -NoProfile -ExecutionPolicy Bypass -File vmm/test-windows.ps1` run
exited 0; log: `logs/native-suite-disk-backend.log`. Independent read-only review
found no actionable issues. The Makefile path was updated but no Linux runtime
test was run. This verifies the shared backend and preserves existing Windows
regressions; it does not verify AHCI or boot Link.

Ruling: separate descriptor preparation from the controller state machine —
`ahci_prdt.h/.c` can establish safe data movement without inventing PCI identity
or completion state. The eventual controller owns command lifetime, reset
cancellation, transferred-byte accounting and interrupt delivery.

The component follows AHCI 1.3.1 sections 4.2.2–4.2.3: command-table alignment,
PRDT placement, descriptor address/length fields and S64A address handling. It
preserves each IOC flag for the future controller. Reserved-field violations are
explicitly rejected as unsupported input; no ATA or HBA error status is invented.

Preparation validates and snapshots the complete descriptor list before data
movement. Copies operate on slices of that snapshot while guest RAM is stable;
host buffers must be disjoint from guest RAM. Rejecting an invalid later
descriptor cannot partially modify an earlier destination. Guest overwrites of
the original descriptor bytes do not change a prepared transfer.

Tests cover both transfer directions, slices across descriptor boundaries,
invalid final ranges, odd addresses/counts, reserved fields, truncated tables,
address overflow, ignored upper addresses in 32-bit mode, 4 MiB entries,
65535 entries, zero-entry lists, release/reuse, and descriptor-overwriting DMA.
Focused tests pass. Full `vmm/test-windows.ps1` run exited 0; log:
`logs/native-suite-ahci-prdt.log`. Independent read-only review found no
actionable issues within this component's contract. Linux build registration
was updated but no Linux runtime test was run. No new guest device is attached.

Ruling: implement the decoded ATA data-transfer executor independently of the
unfinished controller. `ata_disk.h/.c` supports READ/WRITE DMA EXT and FLUSH
CACHE/CACHE EXT; other commands remain explicitly unsupported. This is partial
Task 3 work, not an ATA IDENTIFY implementation or completed AHCI transport.

The matching Link kernel commit
`4e8877d9fb53d62ccb8f1be73f3d11452f6fb495` supplies command constants in
`include/linux/ata.h` and LBA48 taskfile/count handling in
`drivers/ata/libata-core.c`. The executor enforces 512-byte sectors, 48-bit LBA
bounds, zero-count meaning 65536 sectors, disk capacity, direction and readonly
policy. Validated PRDT snapshots scatter/gather real disk data. Reads stage the
whole transfer before publishing to guest RAM; writes require real host flush
before success. Failed writes may have partial persistent effects.

The return value is internal execution status, not ATA status/error bits or HBA
completion. FIS validation, PRDBC, PxCI, interrupt delivery and reset lifecycle
belong to the future controller. Tests cover real data movement, both flush
commands, readonly/direction/range errors, unsupported commands, missing DMA
descriptors, truncated host reads and closed-file failures. Windows and Makefile
test builds include the component; it remains unattached to the guest platform.

Focused ATA tests passed. The full Windows suite exited 0; log:
`logs/native-suite-ata-disk.log`. Independent read-only review found no actionable
issues under the documented validated-PRDT contract. No Linux runtime test was
run. These results preserve existing Gumboz compatibility and validate the host
component; they do not establish a Link boot, desktop or firmware handoff.

Controller-contract research: traced the pinned driver's HBA/engine reset,
software-reset control FIS, PIO IDENTIFY, transfer-mode setup and interrupt
completion paths. The new `docs/link-ahci-boot-contract.md` records function
references and source hashes. In particular, successful PIO input uses PIO Setup
FIS E_Status, whereas other results use D2H Register FIS status. A DMA-only
executor with generic success completion cannot satisfy discovery.

Ruling: implement reset/control-FIS handling and protocol-specific completion as
part of the controller milestone; do not expose a controller that merely echoes
engine bits or clears PxCI. Missing masks, ATA identity/state, error mapping and
physical PCI attachment remain explicit open work. This research changed no
device code; the last full suite remains the run at `5338c91`, not a new run.

Ruling: prepare immutable command/FIS snapshots before implementing device reset
effects. `ahci_command.h/.c` establishes the transport boundary needed to route
control writes separately from disk commands. It does not implement the planned
reset state machine, claim a signature is ready, or complete a command.

The helper accepts the pinned driver's basic direct-SATA Register H2D format,
validates the command list, selected slot, table and complete PRDT, then retains
decoded fields and an immutable copy of the FIS. Unsupported ATAPI, BIST, PMP,
nonstandard FIS length and extension fields return an explicit internal result.
Command-header W/P/R/C flags are preserved, not executed. The FIS command bit
determines command versus control; a nonzero command byte in a control FIS does
not turn it into an ATA command. Semantic validation is still required before
dispatching any decoded command to `ata_disk_execute`.

Sources: pinned `ata_tf_to_fis`, `ahci_qc_prep`, `ahci_exec_polled_cmd`, and
AHCI 1.3.1 section 4.2.2. The helper follows existing serialized/stable-RAM PRDT
ownership and release rules. It never modifies guest RAM, PRDBC, PxCI, FIS
completion areas, interrupts or disk contents during preparation. Tests include
SRST assertion/deassertion encoding, field extraction, flag retention, invalid
slot/list/table/DMA ranges, ignored upper address halves in 32-bit mode,
unsupported input, immutable snapshots, and failure without output mutation.

The SATA-IO 3.1 and 3.4 full-PDF fetches returned HTTP 403 during follow-up reset
research. Search excerpts alone were not used to implement device reset timing
or taskfile transitions. This does not block the independently established
command-format implementation; reset behavior remains required follow-up work.

Validation: the focused command test passed, followed by a full native Windows
suite exit code 0 (`logs/native-suite-ahci-command.log`). Independent read-only
review found no actionable issues within the snapshot contract. The Makefile
registration was updated; no Linux runtime test was run. No new device is
attached and no Link guest integration or reset-completion claim is made.

Reset research acquired a complete ACS-3 draft from an academic mirror; source
identity, SHA-256, inspected pages and access failures are recorded in
`docs/ata-reset-source-inventory.json`. This adds command/settings evidence but
does not close the transport contract. No device code or tests changed in this
research pass; the latest full-suite result remains the run at `aa1ea4d`.

The next research pass recovered the full SATA 3.0 Gold specification through a
dated archive snapshot. Its payload SHA-1 matches the archive CDX digest; SHA-256,
revision, size and inspected pages are recorded in the source inventory. See
`docs/sata-device-reset-design.md` for implementation ownership and acceptance
tests. The software-reset source-access gap is resolved for this revision; the
device/controller implementation and profile selection are still open.

Implemented the internal basic virtual-disk SRST lifecycle (`ata_device.h/.c`)
using the recovered SATA 3.0 state sequence. Assertion, diagnostics, pending
result and idle remain separate. Diagnostics check geometry and actually read
the first and last backend sectors; truncated/closed files produce failed results.
Reset neither writes media nor reports success merely because a request arrived.

Ruling: the model's diagnostic checks and status bits are explicit virtual-disk
profile choices; they are not physical Link observations. The model starts
unavailable and requires SRST for this testable subset. It must not be attached
as a complete disk until power-on/COMRESET, IDENTIFY, settings and FIS/IRQ behavior
are implemented. The generic AHCI controller keeps ownership of those transport
effects and must publish a reset result before acknowledging it to the device.

Tests exercise original-driver-style SRST snapshots, command gating, immediate
deassertion, repeated assertion, failed real diagnostics, non-consuming result
inspection, stale diagnostic/acceptance/command generations, counter exhaustion,
readonly policy and retained disk bytes. A new internal `ATA_DISK_NOT_READY`
result distinguishes lifecycle rejection without inventing an ATA error register.

Independent read-only review found no actionable correctness issues within this
internal contract. Optional coverage suggestions retained for future work:
zero/one-sector and over-LBA48 geometry, plus blocked READ/FLUSH cases alongside
the current blocked WRITE tests. These are coverage limits, not demonstrated bugs.

Validation: focused lifecycle tests passed after the initial missing-header
failure. The full native Windows suite exited 0; log:
`logs/native-suite-ata-device.log`. Makefile registration was updated but no
Linux runtime test was run. This validates device-layer behavior and preserves
existing Windows regressions, not AHCI publication or original Link discovery.

Controller integration research identified a correction to the initial reset
design: transport acceptance and guest-memory publication need distinct ownership
states. The receive-path source references and proposed integration cases are in
`docs/sata-device-reset-design.md`. The SATA D2H interrupt bit must also be kept
independent of nIEN; reset-specific interrupt policy remains unimplemented.
No runtime behavior changed and no tests were rerun for this documentation-only
pass. The latest full native suite remains `logs/native-suite-ata-device.log` at
`a6daf76`. Neither Gumboz blocker nor Link guest discovery is resolved.

Implemented an internal D2H receiver with copied FIFO ownership, deferred stopped
publication, running active-command completion, fatal taskfile handling and
generation invalidation. Tests check real memory effects and unchanged state on
publication faults. It is registered in the Windows build suite and Makefile.
This does not attach an AHCI controller, generate reset FISes or implement global
interrupt delivery. The device acknowledgement API remains unwired.

Independent read-only review found no P1/P2 issues in the scoped implementation.
Both suggested coverage additions (stopped FB relocation and stale publication
while a newer FIFO is pending) were added and passed the focused test.

Validation: full native Windows suite exit 0 in
`logs/native-suite-ahci-receive.log`. The final two review-driven test additions
also passed in `test-ahci-receive-review.exe`; device implementation was unchanged
during the full run. Evidence recording now includes receiver source, tests,
binaries and the suite log. Makefile registration is present; no Linux execution
was performed. Task 2 remains incomplete: this is a receive component, not the
complete AHCI controller or a new guest boot milestone.

Added host-to-device SRST integration in `ahci_control.h/.c`: prepared control
snapshots now drive actual device reset phases and HBA BSY/CI/signature-request
state. The scope requires established engine selection and link quiescence;
there is no simulated success for PHY/SYNC escape. Generation exhaustion,
outstanding receive work and unsupported control modes fail without mutation.
The original driver's assert/deassert sequence leaves real diagnostics and
response delivery pending. Header R/C flags and selected CI bits are tested
independently; no-data control transfers initialize the byte count to zero.

Reset I-bit research did not establish the ordinary-disk rule. Do not apply the
port-multiplier control-port rule or parallel-ATA interrupt behavior to this
serial endpoint. Device-to-host reset generation and guest attachment stay open.
See the reset design for the published-source boundary and T13 access result.

Read-only review found no confirmed P1/P2 defects in this internal scope. Its
byte-counter ownership question led to an explicit zero initialization and a
failing-then-passing test seeded with prior transferred bytes. Additional tests
cover independent R/C flags, a nonzero slot, unrelated CI bits, stale receiver
tokens and unchanged state on device-generation exhaustion. The implementation
still requires a real owner for command selection, engine activity and quiescence.

Validation: the full native Windows suite passed on the final code (exit 0,
`logs/native-suite-ahci-control-reviewed.log`). An earlier passing run preceded
the byte-counter clarification and is not used as evidence for that change.
Focused integration tests also passed. Makefile registration was updated without
a Linux execution claim. Original guest images were not patched. End-to-end reset,
Link discovery and firmware-to-kernel handoff remain unverified.

Hardware-evidence pass recovered the coreboot board-status Git archive and
extracted its Link kernel log/config at a pinned commit. This provides a direct
published observation of SATA `8086:1e03`, class `010601`, AHCI 1.3, 32 slots,
six ports and mask `0x1`. It replaces reliance on an ambiguous Debian page or
the driver's list of supported IDs. See `docs/link-pci-evidence.json` for blob
and SHA-256 verification. The observation uses replacement coreboot, not the
selected Google firmware; revision/subsystem IDs, complete capabilities and
reset values remain open. No runtime behavior changed or guest test was run.

Manufacturer correlation identifies the observed LPC `8086:1e5d` as HM75.
The coreboot C216 config label must not be treated as an exact desktop/server
SKU. Added Intel document/section provenance and distinguished conditional C1
revision data from the board log's missing revision readout. The boot contract
now records why PCS programming needs port-state effects rather than a stored
word. This is evidence and design progress only; no emulator code or regression
results changed. JSON/source assertions and whitespace checks passed.

Implemented the internal fixed-configuration PCS port substate: independent
enables, current observation and latched presence, with per-port cancellation
tokens and atomic exhaustion handling. Unavailable enables stay zero; software
cannot write presence. ORM retry requests remain unsupported. Tests exercise
disable/re-enable with stale callbacks, removal versus latched presence,
independent ports, reserved/RO writes, excluded ports and power-reset state.
The component is registered in Windows/Makefile tests and evidence recording.
It is not attached to PCI or an AHCI engine; mode selection, PHY negotiation and
whole-controller reset/integration remain necessary.

PCS validation completed: read-only review found no blocking component issue;
its initialization coverage suggestion was applied. The full native Windows
suite exited 0 (`logs/native-suite-pch-sata-ports.log`), including existing guest
regressions and the new component tests. This does not establish Link boot or
advance either unsupported Gumboz register boundary.

Task 3 interrupt progress: added pin-mode interrupt tiers borrowing the D2H
receiver's actual cause storage. Tests use real receive DMA and cover masking,
late enable, multiple ports, W1C ordering, SError-owned RO causes and error
completion without command retirement. The owner must synchronize after each
source transition; no PCI/IOAPIC attachment or Link boot is claimed.
Ruling: implement the documented interrupt tier before a complete MMIO engine,
because the existing receive component already supplies real publication
events. This exposes the shared status/ownership contract without inventing
missing PHY, reset, IDENTIFY or board-profile behavior. Full AHCI acceptance
remains the original Link kernel discovering and using the virtual disk.

Interrupt validation: the initial native test failed for the missing module;
the completed focused test and full native Windows suite passed (exit 0,
`logs/native-suite-ahci-interrupt.log`). README now distinguishes the two target
states and explicitly identifies the absent Link attachment. Task 3 remains
incomplete: PIO/IDENTIFY and controller-level completion are still required.

Task 3 PIO progress: implemented setup plus single-data-FIS PIO input using shared
receive/taskfile ownership, real scatter DMA, E_Status-driven retirement and
PIO/descriptor causes. Tests include cancellation, aliasing, later invalid DMA,
polling and two PIO blocks per command. Initial missing-header test failed;
a subsequent aliasing regression exposed and fixed setup overwriting CLB.
Review found no blocking defect under the documented owner contract.

Ruling: leave IDENTIFY output unimplemented until its capability contract is
coherent. ACS-3 4.4 requires commands beyond our DMA/flush subset for 48-bit
support; a blank version also changes the original driver's discovery path.
See `docs/ata-identify-contract.md`. PIO transport is now available to the future
device producer without making unsupported capability or device-identity claims.

PIO validation: focused tests and the full Windows suite exited 0, recorded in
`logs/native-suite-ahci-pio.log`. Existing D2H, software-reset and interrupt tests
also passed with the shared PIO ownership fields. Source/transport limitations
are recorded in the boot contract. No new guest attachment or Link boot occurred.

Discovery research follow-up: SATA 3.0 13.2.1 requires IORDY and minimum
PIO/MWDMA/UDMA reporting, so a generic minimal ATA response with those bits
cleared would not implement this serial-disk contract. Pinned Link libata sets
transfer mode and then revalidates IDENTIFY. Recorded the exact word/section map,
mode encodings, separate reset domains and acceptance checks in
`docs/ata-identify-contract.md`. Rechecked SATA PDF and driver hashes. This is new
contract evidence; no runtime changes or new test results. Next dependency is
coherent transfer-mode state and IDENTIFY projection, alongside remaining required
commands, not a constant success response to SET FEATURES.

Mode-state implementation: added decoded SET FEATURES 03h/66h/CCh operations
inside the existing ATA device, gated by ready/idle state and captured generation.
PIO selection, mutually exclusive DMA families and SRST preservation/restoration
are real retained state. Tests cover transitions, invalid encodings, stale work,
explicit preservation, and reset-token exhaustion without mutation. No IDENTIFY
response, guest dispatch, completion FIS or COMRESET implementation is claimed.
Review found no blocking state defect and corrected the discovery references to
SATA 3.0 13.2.1 (ATA devices), confirmed against the original source.

Mode validation completed: full native Windows suite exit 0, recorded in
`logs/native-suite-ata-modes.log`; focused tests also passed. Next priority from
the user is an original-Link integration probe and first AHCI transactions,
before further isolated command expansion. Keep driver binding, disk discovery
and verified root mount as separate acceptance gates.

Original-Link probe exposed a prerequisite before AHCI transactions: the stock
KERN-B entry reloads DS=18h, but the Windows loader had no matching guest GDT.
The first run stopped at 100010h. Corrected the documented Linux 32-bit handoff
with a real guest GDT and matching register selectors, without kernel patches
or KEEP_SEGMENTS bypass. Repeating the same bounded command passes decompression
and kernel entry, then times out before observed PCI enumeration. Added the
original-kernel loader regression. Scope/provenance: `docs/link-loader-probe.md`.
This uses the existing Gumboz harness with no disks or persistent attachments;
it is not Link-platform/AHCI integration evidence.

Loader validation completed: full Windows suite exit 0, including the new
original-Link test (`logs/native-suite-link-gdt.log`). L1 AHCI binding, L2 disk
discovery and L3 verified root mount remain open. No additional ATA command was
added after the user's integration-first direction.

Post-entry investigation: original Link kernel is in its early-exception halt
loop, not waiting for storage. Stabilized addresses with diagnostic nokaslr,
extracted the original ELF, and captured the saved exception frame with an opt-in
bounded host-side stack reader. Vector13/error0 occurs at RDMSR C0010015 in the
pinned AMD CPU initialization path. WHP's explicit read/write interception test
for this MSR succeeds; no register value or write behavior has been invented.
CPU/profile coherence is a prerequisite to the requested AHCI transaction trace.
Exact source, ELF hashes and commands are in `docs/link-loader-probe.md`.

Exception-diagnostic validation completed on 2026-11-19: two interrupted runs
remain recorded as incomplete; a separately tracked final process completed the
full native Windows suite with exit 0 (`native-suite-link-exception-final.log`
and `.exit`). A new read-only initial WHP CPUID query reports AuthenticAMD,
signature 00a60f12 and extended-power EDX 100h. It compiled cleanly and returned
valid JSON. This confirms the current CPU exposure independently of the kernel
exception trace; it is not a Link/Intel CPU implementation. Next work remains
CPU-profile coherence before an honest AHCI guest transaction trace.

Intel-profile prerequisite experiment: pinned original early_init_intel uses
MSRs 1A0h and 8Bh. A separately compiled variant of the native capability probe
shows WHP rejects explicit read/write interception for both at partition setup
(0xc0350006), while its control and HWCR interceptions execute. This narrows the
available backend mechanism; it does not establish default MSR behavior or rule
out a coherent Intel profile. No runtime or guest changes. Details, source hashes
and reproduction are in docs/link-loader-probe.md. L1/L2/L3 remain open.

Default-MSR follow-up: a standalone protected-mode execution probe confirms
1A0h reads/writes fault on this host, while 8Bh reads and zero writes complete.
The separate dedicated read bitmap successfully intercepts 8Bh, but 1A0h still
faults. The zero-write/CPUID/read sequence was also measured. This identifies a
usable 8Bh read mechanism and the remaining 1A0h handling prerequisite, without
changing runtime CPU identity or emulating arbitrary register values.

Pinned Intel SDM 335592-072US locally and traced model 06_3AH through section
2.12 to table 2-20. Added docs/link-cpu-contract.md: register field scopes,
CPUID/instruction dependencies, reset versus direct-loader handoff distinction,
and conditions for narrow exception handling. In particular, the target table
reserves bit 3; importing a generic thermal-control field would be incorrect.
No complete original-firmware register value is established. No device changes.

Exception-mechanism prerequisite: added a permanent WHP integration test that
compares native and intercepted/reinjected #GP frames for a bad MSR and an
unrelated bad selector. Error codes 0/20h, saved EIP/CS/EFLAGS and operand GPRs
match without advancing fault RIP. Full native suite completed with exit 0
(`logs/native-suite-exception-delivery.log` and `.exit`). Coverage is CPL0
32-bit protected mode; long mode and other exception cases remain open.
No runtime MSR emulation or Link CPU profile was added.

Long-mode exception prerequisite completed: the same regression now exercises
real paging, 64-bit GDT/IDT descriptors, an unaligned original RSP and full-width
operand preservation. Native/reinjected six-qword frames match for both faults,
including original SS:RSP. Eight partitions cover mode/fault/delivery cases.
Full native suite passed with exit 0 in native-suite-long-exception-delivery.log
and its .exit file. No runtime profile or MSR emulation changed.

Added unattached intel_misc state component: explicit owner-supplied snapshot,
06_3AH reserved-bit validation, retained reads, bit22 writes coupled to a
leaf0 maximum helper, and atomic explicit rejection of all other transitions.
No guessed reset value or architectural #GP substitution. Tests reproduce the
original kernel's read/clear/write algorithm host-side and cover failure/state
preservation. Full native suite passed exit0 (native-suite-intel-misc.log and
.exit); read-only review found no blocking issues. Complete CPUID dispatch,
other feature ownership and runtime MSR bridge remain prerequisites to attachment.

WHP component integration: synthetic long-mode code now exercises CPUID, RDMSR,
clear-bit22/WRMSR and readback through a test-only dispatch loop. Guest observes
maximum 2 then 13 with readback1801h; unsupported bit0 write stops at WRMSR;
unrelated MSR fault reaches its IDT handler. Default vendor outputs preserved.
Three partitions passed focused execution and full native suite exit0
(native-suite-whp-intel-misc.log/.exit), with no blocking review findings.
No production decoder or original-guest Intel profile was added.

Replaced RIP-as-physical indexing in the register fixture with reusable
execute-validated WHP instruction fetch. Per-byte translations handle virtual
page crossings with noncontiguous physical backing; output commits only after
all bytes succeed. Tests cover missing/NX pages, RAM bounds, aliasing, overflow,
1..15 byte limits, and RAM/register/output preservation. Full native suite
passed exit0 (native-suite-whp-fetch.log/.exit), review found no blockers.
CS:RIP calculation, opcode/prefix decoding and runtime attachment remain open.

Added qualified long-mode 1A0h fault decoder: profile/CPL/vector/error/MSR gates,
bounded translated-byte fetch, unprefixed RDMSR/WRMSR classification, explicit
unsupported-prefix/mode/overflow stops, and untouched rejection output. The WHP
fixture now uses it and tests prefixed RDMSR stopping at original RIP. Full
native suite passed exit0 (native-suite-intel-decode.log/.exit). Review found no
blockers; its fault-metadata test-hardening suggestion was applied and all four
focused WHP cases reran successfully (whp-intel-decode-reviewed.log). No original
guest or production runtime attachment; coherent Intel profile still required.

CPU profile research found a published AIDA64 i5-3427U/306A9 Dell XPS report.
Pinned raw HTML and added reproducible CPU-only extraction (four CPUs,28 rows
each) in link-cpu-reference.json. Repeated leaves preserve occurrence order with
unknown input ECX; no guessed subleaf numbering. MSR1A0=850089h includes bit3,
which the pinned SDM table calls reserved, so the current zero-reserved snapshot
policy cannot import it; do not mistake that component limit for physical
hardware invalidity. Other published same-signature InstLatX64 captures examined
were different SKUs and were not substituted. No runtime changes. Extraction
reproduction, APIC-ID consistency, unknown-index preservation and changed-source
rejection passed; full device suite was not rerun for this evidence-only change.

Implemented explicit observed-bit preservation in intel_misc: only opaque bit3
can be opted into, strict initialization remains unchanged, and all writes
outside bit22 still stop without mutation. Host tests preserve the published
snapshot without assigning bit3 semantics; fifth WHP case preserves a synthetic
bit3 through real RMW instructions. Review found a new read-output alias into
preserved_mask; regression reproduced it, guard fixed it. Final full native
suite passed exit0 (native-suite-intel-preserved-final.log/.exit), including
the alias and all-defined-fields tests. Earlier pre-fix suite is recorded
separately. No Dell configuration was selected for the production Link guest.

Isolated the rejected WHP legacy XSAVE configuration: with explicit capability
banks, removing CET shadow-stack support permits XSAVE/XSAVEOPT/AVX mask7.
The accepted backend reports x87/SSE/AVX-only state and maximum size340h without
CPUID overrides. Controlled per-bit and CET comparisons are retained in
link-xsave-probe.md and raw logs. New permanent synthetic guest regression
executes XSETBV/XGETBV, YMM0 XSAVE/XRSTOR and invalid AVX-512 XCR0 rejection.
Focused test and full native Windows suite passed exit0 (native-suite-xsave).
Review found no blockers. This resolves a backend configuration dependency,
not Intel identity/MSR integration or original Link AHCI discovery. The next
step remains a coherent runtime CPU profile before the original storage probe.

Follow-up investigated original early_init_intel's 8Bh signature sequence.
Separate read/write MSR action-list requests also fail at setup for1A0/8B;
DEADBEEF control executes every requested intercept. Native8B writes with
nonzero upperword complete but subsequent reads remain00000000_FFFFFFFF,
with and without CPUID. Dedicated read bitmap still exits only on reads.
Standalone experiments preserve raw results (actionprobe exit1, classified
behaviorprobe exit0); neither installs a fake revision or changes the runtime.
See link-microcode-interface.md. Exact write contract/ownership remains to be
resolved; direction splitting does not solve interception on this host.

Added an internal synchronous READ DMA EXT dispatcher joining command decode,
PRDT validation, actual ready-device backend reads, D2H publication, byte count,
CI and interrupt causes. It preflights completion/data aliases and both reset
generations; unsupported commands and backend failures stop without fake FIS
success. No PCI/MMIO attachment or original Link driver integration yet.
New integration test verifies file-backed scatter reads, completion bytes,
PRDBC, unrelated slot preservation and interrupt tiers. Full Windows suite
passed exit0 (native-suite-ahci-dma-read). Review-requested IOC boundary/full-FIS
assertions plus backend-failure isolation passed in a separate focused run;
implementation source was unchanged during the full suite. Engine/reset
ownership, IDENTIFY and normal error completion remain required before storage
discovery; L1/L2/L3 remain open.

Added ahci_issue to own W1S queue submission and bounded round-robin selection
over the integrated read path. One step issues one command; gate/readiness
deferral causes no DMA. Unsupported dispatch retains CI with explicit stop and
selected-slot diagnostics. A separate quiescent ST-stop hook clears CI and
invalidates receiver tokens while preserving ATA state; actual engine drain,
CR/FR and register/PCI state remain outside this module. Tests exercise fairness,
1/32-slot bounds, all gates, stale bindings, stop preservation and overflow.
Full native suite passed exit0 (native-suite-ahci-issue); static review found no
defects. Next integration still requires the actual engine/register owner and
discovery/reset path. This does not enable original Link AHCI enumeration.

Engine-contract follow-up found that quiescent stop retained current_slot,
contrary to AHCI1.3.1 P:StartBitCleared (5.3.2.10), which clears CCS. Added a
regression completing slot31 before stop; it failed on the old implementation.
The stop hook now clears current_slot; focused and full native Windows suite
passed exit0 (native-suite-ahci-stop-ccs). Original Link source confirms separate
CR/FR waits. Engine control, FIFO retention and buffer-relocation guards remain
the next implementation work; no new guest discovery claim.

Added ahci_engine as an internal synchronous owner of command and FIS-receive
enable/running state, validated buffer bases, pure state views, FIFO ingress and
explicit publication, and queued READ DMA EXT execution. Receive-disabled FIFO
contents survive base relocation; BM/AE gates prevent DMA. Active-work stops
return unsupported unchanged, with no asynchronous-drain or full PxCMD claim.
Full native Windows suite passed exit0 (native-suite-ahci-engine); review found
no blocking defects. Review-requested gate/address/PIO rejection tests passed
separately (ahci-engine-reviewed), with implementation unchanged during suite.
Next: PCI/MMIO register integration and discovery/reset/IDENTIFY, retaining the
separate CPU initialization blocker and open L1/L2/L3 gates.

Added an internal ahci_port DWORD register adapter over the shared engine and
IRQ owners. CLB/FB split writes preserve intermediate addresses while stopped;
activation validates buffers. CI submission and explicit scheduling perform
actual file-backed DMA/completion, with IRQ synchronization and pure reads.
Unsupported registers/commands stop explicitly. Full native suite passed exit0
(native-suite-ahci-port). Review found no blocking defects; extra slot31,
source-binding, upper-write and unsupported IDENTIFY coverage passed separately
(ahci-port-reviewed), with implementation unchanged. PCI attachment, global HBA
registers, PHY/reset and coherent discovery/IDENTIFY remain open; this does not
cross any original Link guest-integration gate.

Connected completed ATA SRST diagnostics to AHCI D2H receive ownership through
ahci_control_reset_response. Device transmission retires at ACCEPTED/IGNORED;
host DMA remains a separate lifecycle operation. Failed diagnostics remain
unavailable, and rejected delivery retains the pending result. The serializer
requires explicit application interrupt state independently of nIEN; selecting
the actual SRST interrupt policy remains unresolved, with no hardcoded default.
Full final native suite passed exit0 (native-suite-ahci-reset-response-final);
focused strengthened encoding coverage also passed (ahci-reset-response-focused).
Review found no blocking defect. No original guest attachment/discovery claim.
Next integration must classify control requests separately from ready-device
data commands, retain both generations across SRST, and connect diagnostics/FIS
progress to the engine scheduler without polling-driven completion.

Connected SRST control command selection to ahci_issue_step. Command decoding
precedes ready-device gating, so assertion/deassertion can reach the actual
device control state while ordinary commands remain held. Control transmission
has distinct results from completed data I/O; successful assertion rebinds the
receiver epoch. Tests submit the original R+C/ordinary two-FIS sequence through
port CI, explicitly execute diagnostics and response delivery, then verify real
data I/O resumes. Rejected controls preserve state; active reset work prevents
a fake successful engine stop. Full native suite passed exit0
(native-suite-ahci-srst-schedule), focused isolated readiness coverage passed
(ahci-srst-schedule-focused), and review found no actionable defects. Reset
interrupt policy and automatic diagnostic/response service remain explicit
dependencies, as do PHY/COMRESET, discovery/IDENTIFY and PCI attachment. No
original Link guest integration gate has been crossed.

Engine now owns pending SRST diagnostic work and captures receiver/device
epochs at successful deassertion transmission. Explicit scheduler progress
runs actual diagnostics, then requires a known application interrupt state
before transferring the response to the FIFO; UNKNOWN returns a distinct
unresolved-policy result. Host DMA remains separate. Tests cover stale epochs,
failed diagnostics, backpressure, disabled DMA, a retired control slot with
still-owned diagnostics, and cancellation by a newer assertion. Full native
suite passed exit0 (native-suite-ahci-reset-progress); expanded focused tests
passed (ahci-reset-progress-focused). Static review found no actionable defects.
The full HBA event loop, interrupt policy, PHY/COMRESET, IDENTIFY and PCI
attachment remain open; no original Link guest discovery is demonstrated.

Added ahci_hba as an internal AHCI-only global/register router over existing
ports and IRQ state. Routes 100h+n*80h banks, exposes shared IS/PI and IE gating,
and preserves sticky interrupt acknowledgment semantics. HR, capability/version
registers and other unsupported accesses stop explicitly. Bindings reject shared
device state and inconsistent slot counts/address widths. A two-port 0/31 test
executes actual backend DMA through the router and verifies source isolation,
late enable, PCI pin masking, gating and atomic HR rejection. Focused and full
native suite passed exit0 (native-suite-ahci-hba); review found no actionable
defects. This is not the physical HM75 capability profile or PCI attachment.

Added a partial ahci_pci adapter over the HBA router and existing memory BAR.
BAR5 relocation, memory decoding, bus-master DMA and interrupt-disable gates
are owned coherently. BME falling edge preflights every engine stop before
committing any port, preserving atomic rejection of unsupported active drains.
Tests exercise real backend reads, MSE-independent DMA, multi-port rejection,
retained causes and malformed configuration offsets. Full native Windows suite
passed exit0 (native-suite-ahci-pci); independent review found no actionable
defects. PCI identity/Status/capabilities and Windows attachment remain absent;
this does not advance original Link L1/L2/L3 guest integration gates.

READ VERIFY executor progress: 40h/42h now perform actual file-backed reads
without host data transfer, with 28/48-bit range bounds and zero-count expansion.
Regression exercises the missing final sector of a 65,536-sector request before
adding it and verifying success, plus closed descriptors and untouched DMA
buffers. These are internal outcomes, not ATA error taskfiles or AHCI dispatch.
Focused test failed before implementation and passed afterward. Independent
review found no actionable defects; full native Windows suite passed exit0
(native-suite-ata-verify). IDENTIFY and original Link storage discovery remain
unimplemented/unachieved respectively.

Connected READ VERIFY EXT 42h to a separate non-data dispatcher through the
existing issue/engine/port/HBA/PCI path. Real backing reads precede normal D2H
publication; completion retires CI, writes zero PRDBC and raises DHRS without
payload DMA. Unsupported inputs, aliasing and backend errors stop unchanged.
The PCI test initially failed because 42h was not dispatched. Full native suite
passed exit 0 (native-suite-ahci-nondata). Review found a test acknowledgment
address error (PxIE instead of PxIS); corrected fresh-interrupt assertions and a
distinct payload sentinel passed separately (ahci-nondata-focused), with no
production changes during the full run. No dispatcher defects were found.
ATA error FIS, other non-data commands, IDENTIFY and original Link discovery remain
unfinished; this is host-driven controller integration evidence only.

SET FEATURES transfer mode (EFh/03h) now reaches the device through non-data
AHCI dispatch. Device state is staged and committed with successful validated
completion. The PCI test exercises UDMA5, MWDMA2 and IORDY disable, plus atomic
rejection of unsupported mode/subcommand/count and aliased completion buffers.
The test failed before routing and passed afterward; independent review found
no actionable defects. Full native Windows suite passed exit 0, recorded in
native-suite-ahci-set-mode.log/.exit. IDENTIFY projection, other SET FEATURES
subcommands, error FIS and original Link guest discovery remain unfinished.

Unsupported EFh/03h transfer modes now produce the specified ATA ABRT response
through AHCI instead of stopping before any device response. A distinct
DEVICE_ERROR result preserves CI/slot/PRDBC and mode state while publishing the
error FIS, TFD and TFES. The PCI test verifies those effects and that interrupt
acknowledgment does not recover the receiver. Its behavioral assertion failed
before implementation, then passed. Review found no actionable defects. Full
native Windows suite passed exit 0 (native-suite-ahci-abort). Other ATA errors
and controller recovery remain unfinished; no new original Link boot gate passed.

Added AHCI non-busy taskfile-error stop/restart recovery. ST clearing discards
failed queue ownership and exits the error-wait state while retaining device
state, TFD, IRQ causes and completion memory. Tests exercise actual ABRT,
ineffective IRQ acknowledgment/ST rewrite, rejection of busy/pending/PIO work,
restart and successful mode selection, and unacknowledged TFES across stop.
Normative AHCI 5.3.16.6 permits retaining CR until ST is cleared; that existing
policy is unchanged. Focused assertion failed before implementation and passed
afterward; independent review found no actionable defects. Full native Windows
suite passed exit 0 (native-suite-ahci-error-restart). This does not implement
hung-device, asynchronous DMA or COMRESET recovery, or prove Link discovery.

Connected WRITE DMA EXT and FLUSH CACHE/EXT through AHCI. Strict read/write
entry points share preflight; write requires header W, actual backend write
and flush before completion. Non-data flush dispatch uses the real backend.
PCI tests verify changed temporary-file bytes, PRDBC and completion causes;
read-only, wrong-direction, metadata-alias and unavailable-flush cases do not
publish success. The test failed on missing write routing before implementation
and passed afterward. Independent review found no actionable defects. Full
Windows suite passed exit 0 (native-suite-ahci-write-flush). Partial backend
write/flush failures may alter media; no rollback or physical durability claim.
IDENTIFY and original Link driver discovery remain incomplete.

READ SECTORS EXT 24h now uses a separate device payload operation and the PIO
setup/data path through PCI/HBA. Complete prefetch precedes guest publication;
each sector uses the specified intermediate/final E_Status. Tests verify two
sectors, short-backend atomicity, PSFIS/PRDBC/PSS/IOC and absence of extra D2H.
Review caught quadratic PRDT scanning; a validated command-scoped cursor now
advances linearly. A 32 MiB / 65,535-descriptor test covers the former worst case,
a descriptor spanning blocks, malformed late entries and stale/wrong-size calls.
The reviewer confirmed the fix with no further findings. Initial suite passed
but predates the cursor; final full native Windows suite passed exit 0 in
native-suite-ahci-pio-read-final. No IDENTIFY response or original Link storage
discovery is demonstrated. PIO output and general read-error FIS remain open.

WRITE SECTORS EXT now follows PIO output setup/data/final-status semantics.
Separate stream direction checks guard guest-to-device gathering; first setup
I=0 and later I=1, all ending statuses busy. Actual device write/flush precedes
D2H completion. Backend failure after gathering retains observed PIO progress
with an explicit stop, without final status or CI retirement. Tests cover split
PRDs, direction checks, two-sector file contents and failed backend progress.
Initial API/dispatch assertions failed before implementation and passed after.
Review found no actionable defects. Full native Windows suite passed exit 0
(native-suite-ahci-pio-write). General ATA error mapping, IDENTIFY and original
Link disk discovery remain incomplete.

The shared AHCI model now has a permanent synthetic WHP guest integration test.
Actual guest OUTs configure BAR5/MSE/BME; guest stores build the command table
and PRDT and program the HBA. A real file read supplies payload DMA, observed
by subsequent guest loads. Tests cover BME gating, retirement, completion
causes/W1C and a specifically classified out-of-RAM PRDT rejection. Read-only
review caught an overly broad failure assertion; the corrected test was
compiled and passed in the full Windows suite (native-suite-whp-ahci, exit 0).
Reset readiness is an explicit fixture. CPU IRQ delivery, PCI enumeration,
production backend attachment and original Link L1/L2/L3 remain unfinished.

A third synthetic WHP AHCI case now drives the existing PIC model through a
test-only IRQ6 route. Guest PIC/ELCR programming, IF gating, PIC masking, late
unmask, two real DMA completions, two interrupt handler invocations, AHCI W1C,
PIC EOI and IRETD stack restoration are verified. Local-APIC mode matches the
production pending external-interrupt environment. Independent review found
no actionable issue. The full Windows suite passed with exit 0 in
native-suite-whp-ahci-irq. Link routing, interrupt-window notifications and
halted-VP wakeup are outside this test; production models are unchanged.

Implemented the internal HBA register-reset phase, preserving DMA bases and
capability bindings while stopping engines, invalidating queued/FIFO/PIO/reset
ownership and clearing interrupt state. All ports preflight atomically; a late
generation overflow leaves earlier ports untouched. ATA device/media lifecycle
is separate, and GHC.HR remains unsupported pending COMRESET. Initial absent-API
test failed; focused and full Windows suite passed (native-suite-ahci-reset-registers,
exit 0). Review strengthened interrupt-clear coverage using actual completed
reads; the later test-only refinement passed separately in ahci-reset-registers-reviewed.
The full suite used the same final production implementation. No Link boot gate
was crossed.

The device-side COMRESET sequence now has a distinct held state, generation
invalidation, explicit release to diagnostics, and real backend validation
before response acceptance can make the device available. Non-SSP transfer
defaults are restored independently of the SRST preservation policy. Published
SATA rules support nIEN-independent reset and hardware-reset preemption of
asserted SRST; those cases pass, including a post-reset backend read. The last
control-FIS byte is retained while phase owns active reset state. Unknown
control bits still fail atomically. Initial missing-API and conservative-nIEN
tests failed before implementation/refinement. Independent review found no
actionable issue; final full Windows suite passed exit 0 in
native-suite-ata-comreset-final. PHY/OOB, negotiated link state, reset response
interrupt policy and AHCI wiring remain unfinished.

The internal HBA owner now atomically composes controller-register reset and
ATA COMRESET assertion. Both device and receiver generations gate release;
hardware reset diagnostics and status publication use the stopped-engine path.
Tests cover late overflow in either domain, stale and duplicate releases,
held/link gating, failed diagnostics remaining unavailable, deferred receive
DMA and actual successful post-reset disk I/O. Initial missing-API compilation
failed; focused test and full Windows suite passed (native-suite-ahci-comreset-owner,
exit 0). Read-only review found no correctness issues. PHY timing/readiness and
reset I policy remain external inputs. GHC.HR/PxSCTL and production attachment
are not implemented by this helper; Link L1/L2/L3 remain unachieved.

Retrieved AMD 56713 revision 3.05 from its official archive with curl_cffi after
native/WSL curl failures. Pinned archive/PDF/text hashes in
amd-hwcr-source-inventory.json. Its HWCR table (pages 201–202) supplies the
family-19h/model-61h definition, including error-on-write-zero INVD conversion
and CPUID/SMM controls absent from the older table. Stepping applicability and
WHP execution effects remain to be established before reporting runtime state.
This resolves source availability, not Link's original-kernel CPU exception.

The SATA DMA/PIO/non-data dispatchers now ignore nIEN as specified in pinned
SATA 3.0 sections 10.3.4–5 and Appendix C. Stored and incoming nIEN no longer
cause an unsupported-command stop, and completion interrupts remain unchanged.
All four DMA combinations verify real media/FIS/CI/IRQ behavior; PCI tests retain
nIEN across VERIFY, mode negotiation/ABRT, writes, flush and PIO. New assertions
failed before implementation and focused tests passed afterward. Read-only
review found no actionable issue. Full native Windows suite passed exit 0 in
native-suite-ahci-nien. Original Link CPU initialization and storage discovery
remain incomplete; this is a documented device-contract correction.

Pinned Link `ata_build_rw_tf` selects LBA28 for small requests even on an LBA48
device. Added C8h/CAh DMA executor and AHCI scheduling paths with 28-bit address
assembly and zero count meaning 256 sectors. Existing scatter/gather, completion
and flush behavior is reused. Tests cover real data, high-nibble non-aliasing,
128 KiB zero-count read, unsupported upper fields/direction, and PCI dispatch.
Missing-API compilation failed before implementation; focused tests passed.
Read-only review found no correctness issue, and full native Windows suite
passed exit 0 in native-suite-ahci-dma28. This resolves a source-established
driver dependency; IDENTIFY, CPU initialization and original Link L1/L2/L3 are
still unfinished.

WRITE DMA FUA EXT 3Dh now traverses the 48-bit DMA write/flush path before
completion, as required by ACS-3 4.4/7.60. PCI tests verify actual changed media,
completion and failed-backend isolation. A test-only executor instantiation
injects flush failure after a real write and verifies IO/zero completion despite
changed media. Initial unsupported-opcode assertion failed; focused tests and
full native Windows suite passed (native-suite-ahci-fua, exit 0). Review found
no actionable issue. Durability is bounded by host flush semantics, not a
physical power-loss guarantee. IDENTIFY and original Link boot remain incomplete.

Implemented multiple-sector state (virtual maximum 16, power-of-two counts,
zero disables), C6h publication, and extended MULTIPLE PIO 29h/39h/CEh. SRST
obeys revert-default policy; non-SSP COMRESET clears the setting. Disabled
commands emit ABRT, while active commands transfer negotiated full blocks and
the final partial block using real backend data. Tests cover state transitions,
stale/invalid requests, resets, PCI configuration commands and all three data
opcodes. Initial missing-API test failed; focused and full Windows suite passed
(native-suite-ahci-multiple, exit 0). Review found no correctness issues.
IDENTIFY and original Link driver integration are still pending.

Connected EFh/66h and EFh/CCh to the existing ATA reset-default policy through
the PCI-visible command path. Commands preserve current modes and commit only
after response publication. PCI coverage checks both policies, completion,
unchanged state after invalid receive-buffer preflight and actual SRST effects
on a copied selected device state. The new completion assertion failed before
implementation. Review found no correctness issues; the full Windows suite
passed exit 0 in native-suite-ahci-reset-policy. This does not implement GHC.HR,
IDENTIFY, production AHCI attachment or original Link discovery.

## Next integration prerequisite: link state and capability ownership

AHCI 1.3.1 section 3.1.1 defines CAP.ISS=0 as reserved, not "unreported".
Therefore deriving a CAP word solely from current port/slot counts and S64A
would still misrepresent the unfinished link capability. Keep CAP unsupported
until a modeled link supplies a supported generation. Do not populate PxSSTS
from a constant ready value or infer link establishment from ATA diagnostics.

The newly preserved SATA 3.5 Figure 259 (pages 454-457) defines the host
initialization sequence. An implementation needs separate reset assertion,
qualified COMINIT assertion/negation, optional calibration, COMWAKE transmission
and detection, ALIGN acquisition, speed adjustment, and synchronization before
HR_Ready. In particular HR_SendAlign requires three consecutive non-ALIGN
primitives; arbitrary stepping or elapsed time alone must not create readiness.
HR_AwaitAlign has an explicit timeout (32,768 Gen1 Dwords) that restarts reset.
COMRESET requires at least six bursts in multiples of six; lower-layer event
qualification cannot be silently replaced by a fabricated completion flag.

Keep the digital PHY/link model separate from ATA reset diagnostics and AHCI
receive publication. Define virtual-time units and qualified OOB/primitive
inputs explicitly; test held reset, missing peer, interrupted synchronization,
timeout/restart and stale-generation events. Only a completed modeled exchange
may supply the active-link gate. Capability reporting then derives speed limits
from that same model, while PxSSTS reports the actual negotiated state.

This is the next implementation dependency, not an implemented PHY, new
capability advertisement or original-driver result. SATA 3.5 is a reference;
cross-check the chosen virtual profile against the preserved SATA 3.0 contract
before runtime attachment. No device behavior changed in this investigation.

## Digital OOB signaling implementation

`sata_oob` now separates a finite transmitter envelope from a receiver detector.
The implementation is based on preserved SATA 3.0 7.5.1/Table 49 and 7.5.1.2/4,
not an inferred property of a physical Link disk. Time uses one-third nanosecond
ticks, so 160 nominal Gen1 UI burst and 480/160 UI quiet intervals are exact.
Transmit trains contain at least six bursts in multiples of six. Final quiet
exceeds the receiver's maximum off threshold by one tick; the COMWAKE interval
also stays below the specified maximum device post-COMWAKE idle duration.

Receiver instances independently qualify reset/init or wake spacing. Direction
distinguishes COMRESET from COMINIT. Four completed bursts with valid spacing
assert detection; invalid spacing or excessive quiet negates it. Burst-length
checking is omitted as explicitly permitted by 7.5.1. Detection advances from
observed activity edges, not polls or a ready flag. Monotonic absolute time and
generation tokens reject backward/stale events without mutation. Reset clears
qualifications and advances the generation; generation overflow rejects.

Tests cover generated transmitter/receiver exchange, cross-signal rejection,
exact receive bounds and adjacent invalid values, incomplete trains, zero-time
edges, stale events, time/generation extremes and observation without edges.
The initial test could not compile before the new API existed. Focused tests
pass. This component models the digital activity envelope only: it does not
generate encoded ALIGN words, simulate electrical characteristics, implement
the host/device PHY state machines or advertise CAP/PxSSTS. A held-reset owner
must generate continuous signaling, not concatenate finite trains with a quiet
gap and call that uninterrupted reset. A device owner must also transition
from COMWAKE to data within the specified deadline; completing this generator
alone does not establish that later behavior. Production WHP remains unchanged.

Review found no blocking correctness issue; the zero-initialization precondition
was clarified in the public header. The full native Windows suite passed with
exit 0 in `logs/native-suite-sata-oob.log` and `.exit`. Only that header comment
and documentation changed during the run; executable source/tests were stable.

## Serialized OOB reset exchange

`sata_handshake` now owns a digital reset exchange between two powered endpoints:
host COMRESET, device COMINIT, host COMWAKE and device COMWAKE. The basis is
SATA 3.0 Tables 51/52, with optional calibration bypassed. Each operation advances
one transmitter span in modeled time, feeding both its starting activity and
ending-time observation through the existing receiver. Transmitted bursts
alone are insufficient: the receiver must actually qualify and then negate
the signal before the next peer response begins. A dropped wire span is modeled
as idle. This is a serialized initialization path, not independent asynchronous
endpoint state machines.

The successful exchange consumes 24,684 one-third-nanosecond ticks (8,228 ns)
and ends at NEEDS_ALIGN. It neither declares readiness nor runs ATA diagnostics,
publishes reset status or exposes CAP/PxSSTS. Failure to qualify any stage leaves
that stage waiting without a fabricated peer response. Restart invalidates the
previous generation and discards partial receiver work; time/generation overflow
and backward time reject without mutation. The future owner must continue with
data signaling within the device's post-COMWAKE deadline; this owner stops
virtual time at that boundary rather than pretending ALIGN has occurred.

Focused tests cover all four stages, signal assertion/negation, exact virtual
duration, absent and interrupted signals at every stage, explicit ALIGN stop,
restart/stale events and time/generation exhaustion. Initial missing-API
compilation failed, then the implementation passed. This does not implement
power-on ordering, held reset, concurrent signaling, unsolicited COMINIT,
speed selection, ALIGN/SYNC, power management, symbols or electrical behavior.
The production WHP backend and original Link boot result remain unchanged.

Review found no implementation blocker. The full native Windows suite passed
exit 0 in `logs/native-suite-sata-handshake.log` and `.exit`. A subsequent
test-only refinement verifies restart after two and four completed bursts,
including latched qualification, and permits missing first/last bursts when
enough consecutive bursts remain. It passed in `logs/sata-handshake-reviewed.log`.
The full suite covers the earlier test; the focused run covers these stronger
assertions. Production implementation was unchanged throughout validation.

## Gen1 decoded ALIGN/SYNC negotiation

`sata_phy` composes the timed OOB owner with simultaneous decoded Dword
transmission from both virtual endpoints. This explicit single-rate Gen1
profile is not a measured physical Link maximum-speed claim. Each slot takes
80 one-third-nanosecond ticks. SATA 3.0 Table 63 supplies ALIGN, SYNC and D10.2
character values, including their distinct data/control byte classification.
The endpoints consume pre-step peer words, so neither can receive its own
new state in the same slot.

The host acquires device ALIGN, then transmits ALIGN; the device enters its
ready state only after receiving that host ALIGN. The host requires three
consecutive non-ALIGN control primitives before entering ready. Per 7.6,
each newly ready endpoint emits two initial ALIGN primitives, then idle SYNC,
repeating the paired ALIGN at each 256-word boundary. The resulting successful
test exchange takes seven Dwords after OOB, ending at virtual tick 25,244.
This is digital negotiated readiness, not a complete physical/link-layer model.

Tables 51/52 govern failure: after 2,048 unacknowledged ALIGN words the Gen1
device enters DR_Error (no slower rate exists in this profile). A host that
has not acquired ALIGN after 32,768 Dwords restarts OOB and advances the epoch.
Optional calibration is bypassed; optional asynchronous signal recovery is
disabled. Loss toward an already-ready endpoint returns UNSUPPORTED without
advancing time/state; the caller must stop. This also applies when the device
is ready but the host is still synchronizing, preventing a spurious readiness
result through that intermediate state. Recovery from ready-state reception
loss needs further implementation rather than fabricated uninterrupted service.

Tests cover successful exchange, exact words/control bytes and time, periodic
paired ALIGN, interruption of the three-word sequence, both timeouts, missing
OOB delivery, stale restart, invalid direction masks, overflow and atomic
rejection. The missing module initially failed compilation. A regression for
loss at the intermediate device-ready state failed before its guard was added;
all focused tests pass afterward. The model remains separate from AHCI and
ATA reset-status publication: no CAP/PxSSTS or driver-discovery claim yet.
8b/10b coding, analog/PLL behavior, frames/CRC, power management, multiple
rates and general link-loss recovery remain outside this implementation.

Read-only review found no actionable correctness findings. The full native
Windows suite passed with exit 0 in `logs/native-suite-sata-phy.log` and `.exit`.
Executable implementation and tests remained unchanged during the run.

## HBA-owned PHY binding and discovery registers

The HBA can now bind one distinct digital PHY per implemented port while all
engines and receive paths are stopped and have no pending work. Binding is
one-time and makes the HBA the exclusive PHY owner. Unbound legacy component
fixtures retain explicit external link gates and unsupported CAP/PxSSTS.
Bound gates derive readiness from the PHY and ignore the caller's active-link
mask, preventing that mask from inventing link establishment.

CAP describes the virtual implementation: ISS=Gen1, SAM=1, PMD=1, no optional
features advertised; NP spans the highest implemented port, while NCS and S64A
come from the validated engine bindings. This is not the physical HM75 CAP
value or a whole-controller compliance claim. PxSSTS reports no detection
initially, presence after qualified COMINIT, and DET=3/SPD=1/IPM=1 only after
both endpoints complete negotiation. Reads are observational; CAP/PxSSTS
writes cannot change these read-only values. AHCI 1.3.1 3.1.1 and 3.3.10 are
the register-contract references.

Internal coordinated HBA reset now preflights all bound PHY restarts alongside
ATA and receiver reset state, then commits without a fallible tail. The
logical controller-reset phase makes devices unavailable before wire progress.
Timed COMRESET negation releases the held ATA reset through the existing
generation-checked engine API. Diagnostics then wait for actual link readiness;
their completed result still waits at UNKNOWN interrupt policy. No response I
bit is inferred. Autonomous PHY retry stops unsupported in this integration
until a per-port reset owner can apply the required ATA/receiver lifecycle.
External PHY epoch changes and stale ATA/receiver work are rejected.

HBA tests cover ports 0 and 31, incomplete/shared binding rejection, read-only
discovery values, late PHY-generation overflow without partial reset, stale
device work, timed release, presence/ready transitions, UNKNOWN policy stop
and actual backing reads after negotiated reset. The test's eventual I=0 is
an explicit fixture, not a resolved endpoint policy. PCI tests also read CAP
and both SStatus registers through BAR MMIO using pre-negotiated PHY fixtures
and retain existing DMA/PIO/error checks. Initial missing-API compilation
failed; the stale-device assertion exposed a missing pre-step epoch guard,
which was added. Focused HBA and PCI tests passed. GHC.HR, PxSCTL reset and
production WHP attachment remain unfinished; no original Link gate is crossed.

Read-only review found no blocking implementation issues. The full native
Windows suite completed with exit 0 and its final success marker in
`logs/native-suite-ahci-phy.log` / `.exit`. After that run, a test-only
extension exercised the host ALIGN timeout through the HBA and verified
that its unsupported retry leaves both PHYs, ATA devices, receivers and
command engines unchanged. The rebuilt focused HBA test passed in
`logs/ahci-phy-reviewed.log`; production implementation did not change.
CAP coverage currently exercises NCS=0 and S64A=0; other capability bindings
remain a coverage gap. These results do not demonstrate original Link
driver binding, disk discovery, or root mounting. The production harness's
missing AHCI attachment and the recorded early CPU/MSR fault remain separate
prerequisites to collecting the original driver's first AHCI transactions.

## Connect negotiated link events to taskfile and interrupts

Source audit of original `link-libahci.c` confirms that initial configuration
reads HOST_VERSION and controller reset polls HOST_RESET. Those are still
unsupported. Before exposing the reset lifecycle, connect the existing
COMINIT/PhyRdy events to their required taskfile and interrupt effects:
AHCI 1.3.1 sections 5.3.2.4 and 7.3 require busy status on COMINIT, SError
DIAG.X/DIAG.N and the corresponding PCS/PRCS reflections. Use the existing
interrupt owner and preserve separate port/global acknowledgments.

The new regression initially failed because PxSERR was unsupported. The
implementation now reports the two modeled event sources through bound
PxSERR, selects the permitted FFh COMINIT status, and synchronizes IRQ state
after actual events. Tests cover both ports, unrelated-bit acknowledgment,
read-only PxIS reflections, global latch acknowledgment, invalid widths,
no repeated event from later negotiation steps and atomic retry rejection.
The full native Windows suite passed with exit 0 and its final success marker
in `logs/native-suite-ahci-link-events.log` / `.exit`. Read-only review found
no correctness defects. Its requested test-only addition explicitly checks
that global IS remains latched after SError acknowledgment; the rebuilt
focused HBA test passed in `logs/ahci-link-events-reviewed.log`. Production
implementation remained unchanged throughout and after the full run.

Next reset integration must preserve the distinction in AHCI 1.3.1
5.2.2.1 and 5.3.2.1-2: H:Init resets controller state and clears HR;
P:Init then initializes the port and transmits COMRESET. Do not conflate
controller reset completion with later disk diagnostic-response delivery.
HR writes, scheduled progress, cancellation and preserved DMA bases need
their own integration coverage before the unsupported guest-facing reset
path is enabled. The unresolved device reset-response interrupt policy
remains explicit and must not be fabricated to finish this sequence.

## Guest-visible HBA reset request and scheduled completion

Expose HR only on bound PHY profiles. Reuse the all-port atomic reset
preflight/commit, then hold the visible HR bit until an explicit scheduler
completion validates ownership. Do not make reads complete reset. Do not
conflate HR clearing with disk diagnostics or choose an unknown response I
bit. Preserve bases, capabilities, PCI state and already-committed media.
Reject unsupported reprogramming during pending reset; park port work.

The new scheduler test initially failed compilation because the API did not
exist. Focused HBA and PCI tests now pass, covering public reset request,
late preflight rejection, repeated/zero HR writes, stale completion tokens,
no state progress while pending, post-reset negotiation and actual I/O,
plus pending-I/O cancellation through BAR MMIO with preserved guest RAM and
disk contents. The full native Windows suite completed with exit 0 and its
final success marker in `logs/native-suite-ahci-hr.log` / `.exit`. Read-only
review found no correctness defects. After the full run, test-only additions
covered pending IE rejection, stale receiver ownership and late receiver
overflow through the public HR path. The rebuilt focused HBA test passed in
`logs/ahci-hr-reviewed.log`. Production implementation stayed unchanged.

## Match the original driver's port power-up register operation

Audit of pinned `link-libahci.c` identified unconditional ICC Active in
`ahci_power_up`, currently rejected by the bound HBA. AHCI 1.3.1 section
3.3.7 establishes its no-op behavior for the modeled active/negotiating PHY,
and the required SUD/POD read-only ones for SSS=0/CPD=0. Implement at the
bound profile layer, preserving generic engine behavior and rejecting
unimplemented low-power requests before ST/FRE changes.

The initial regression failed on SUD/POD reading zero. Focused HBA/PCI
tests now pass, including original-driver-expression replay and unchanged
PHY/device snapshots. Driver source SHA-256 was rechecked against the
existing pinned inventory. The full native Windows suite passed with exit 0
and its final success marker in `logs/native-suite-ahci-power-up.log` / `.exit`.
Read-only review found no correctness defects. A subsequent test-only
assertion confirms an unsupported ICC request cannot set ST; the rebuilt PCI
test passed in `logs/ahci-power-up-reviewed.log`. Production implementation
remained unchanged during and after the full run.

## IDENTIFY dependency audit

`docs/ata-identify-profile.md` records the next concrete dependencies rather
than selecting capability/version bits to bypass original-driver paths.
Rechecked pinned standards and original libata hashes. New findings:
unreported ATA version invokes the original driver's legacy initialization
path, which validates geometry before tolerating a clean device ABRT; the
MULTIPLE identity fields cover missing C4h/C5h as well as implemented EXT
forms; legacy PIO normalization must distinguish zero=256 from EXT zero=65536.
Implement 20h/30h/C4h/C5h before claiming the corresponding complete disk
profile, then connect state-derived IDENTIFY through real PIO reception.
This audit changes documentation only and makes no new guest/test claim.

## Implement legacy PIO forms required by the identity audit

20h/30h/C4h/C5h now dispatch to the shared real PIO data path. The adapter
decodes 28-bit LBA, rejects upper taskfile fields and wrap, and normalizes
zero count to 256 before calling the EXT-semantic device helper. MULTIPLE
uses negotiated blocks and the existing disabled-mode ABRT. No CHS or new
general media-error mapping is claimed.

The new permanent test initially failed at command dispatch. Its first
post-implementation run exposed an incorrect single-block write interrupt
expectation in the test; corrected it to the existing first-setup I=0 rule.
The focused test now passes for actual file reads/writes, count boundaries,
block completion/interrupts, unsupported inputs and side-effect rejection.
It is registered in the Windows build; an initial full-suite run was started.

Review found that actual backend capacity was checked after PIO publication
for writes. A new assertion reproduced this for a 256-sector disk with
LBA 254/count 3. Shared PIO preflight now rejects the known range error
before allocation, setup FIS or data movement. New tests cover 30h, C5h
and existing 34h with unchanged guest memory, receiver, device and media.
The focused reviewed test passed, and read-only follow-up review found the
issue resolved. The first suite run used pre-fix binaries; final validation
required a separate full-suite run after that process completed.

The first run ended with exit 0. The separate final full suite then rebuilt
and tested the capacity fix and all new assertions, completing with exit 0
and its final success marker in `logs/native-suite-ahci-pio28-final.log` /
`.exit`. Production implementation and tests stayed unchanged during this
final run. This is component evidence only; IDENTIFY and original Link
disk discovery/root mounting remain unfinished.


## State-derived IDENTIFY and legacy initialization response

Implemented a virtual identity with owner-assigned serial, bounded capacity,
512-byte sectors, current transfer/multiple state and ATA integrity checksum.
ECh uses the real PIO receive path; unsupported 91h returns ABRT and preserves
state through ordinary controller error recovery. No physical disk identity
or ATA version compliance is fabricated. See `docs/ata-identify-profile.md`.

New permanent payload and PCI/MMIO tests are registered in the Windows build.
Read-only review identified acceptance of 2^48 sectors, exceeding the declared
IDENTIFY capacity limit. A new test reproduced the error, then the bound was
corrected; max-valid and first-invalid values are both covered. The full
Windows suite was started after this fix with implementation/tests frozen.
Original Link driver binding, disk discovery and root mounting remain pending.

Final validation: the full native Windows suite completed with exit 0 and
its final success marker in `logs/native-suite-ata-identify.log` / `.exit`.
This includes both new permanent tests and the retained original-guest
regressions. Implementation and tests were unchanged during the run.
No Link AHCI driver binding, disk discovery or root mount is established.


## Initial discovery-register sequence

After state-derived IDENTIFY, inspect the original libahci discovery sequence
before adding more commands. CAP and PI exist, but its unconditional VS read
was unsupported; version 1.2+ also requires CAP2. Implemented the fixed 1.3.1
development-layout version and no optional extended capabilities, through the
existing PHY-bound profile only. No physical HM75 identity or complete
compliance is claimed. Test read-only behavior, access validation and reset
retention, then replay the pinned driver read order through PCI.

The new HBA assertion failed on the unsupported VS read before implementation.
After implementation the HBA and PCI focused tests passed. Full native Windows
validation was started with source and tests frozen; review runs read-only.
The CPU contract, production attachment, port control and reset-response policy
remain required before original Link AHCI driver discovery can be demonstrated.

Read-only review found no actionable defects. Full native Windows validation
completed with exit 0 and the final success marker in
`logs/native-suite-ahci-discovery.log` / `.exit`. Source and tests stayed
unchanged during the run; original Link L1/L2/L3 remain unachieved.


## Held port-reset signaling prerequisite

The finite OOB generator cannot be repeatedly restarted to model held PxSCTL
reset: its final quiet would negate COMRESET between groups. Added a held
reset level to the handshake, preserving receiver state and ordinary idle
spacing across six-burst boundaries. Release finishes a complete group and
actual negation; a PHY API exposes this control without clocking the wire or
resetting ATA state. The future port-reset owner still needs to compose those
lifecycles; no guest port-control register was enabled in this step.

Tests first failed to compile for each missing API. The implemented focused
handshake and PHY tests passed, including every release position over three
groups, missing-wire/stale/reset/overflow checks and eventual negotiated link.
Read-only review found no actionable defects. Full Windows validation started
after final source/test changes, with implementation frozen during the run.

Final validation: full native Windows suite exit 0, with its final success
marker preserved in `logs/native-suite-sata-held-reset.log` / `.exit`.
Implementation and tests were unchanged during the run. This remains
component evidence; original Link driver discovery and root mounting are
not established.


## Compose guest port-reset control with PHY and ATA

Added bound PxSCTL DET0/1 handling, preserving the port-reset domain instead
of applying the global reset helper. Require a stopped/quiescent engine;
preflight receiver, device and PHY copies before committing new epochs.
Held reset composes the existing signal model with ATA COMRESET; release only
permits the actual clocked negation to release ATA. Other ports and interrupt
configuration survive. Valid speed/power restrictions are retained, while
offline and reserved DET values remain explicit stops.

New tests initially encountered the older unauthorized-PHY-epoch fixture;
that destructive fixture was moved to the end, then the new test failed on
the unsupported SControl write as intended. Implementation passed focused
HBA and PCI tests. Coverage includes actual >1ms held signaling, release and
negotiation, preserved state and atomic failure. The full suite was started
after final test changes, with source/tests frozen while review runs read-only.
See `docs/link-ahci-boot-contract.md` for remaining limitations.

Read-only review found no correctness defect. Documented the idempotent ATA
assertion case separately from receiver/PHY epoch advancement. Full native
Windows suite completed with exit 0 and final success marker in
`logs/native-suite-ahci-sctl.log` / `.exit`, with source/tests unchanged during
the run. No original Link storage discovery or root mounting is established.


## Audit the actual reset caller before expanding port controls

Pinned libata source shows DET=4 is conditional on speed reconfiguration;
unrestricted speed and reset SPD0 do not take that branch. More significantly,
AHCI hardreset returns -EAGAIN for an online link, and the preserved error
handler requests follow-up SRST even without PMP. The new host probe compiles
the two original decision bodies with synthetic adapters, checks their pinned
hashes and records nine cases. It passed; this is source-derived evidence,
not original-kernel execution. Prioritize the composed COMRESET/response/SRST
path while retaining the unresolved reset-response policy. Do not assume
that adding offline mode alone gets this driver through reset.

No production device changes or full-suite rerun in this audit. The previous
full native suite at a19b8db remains the device-model validation baseline.


## Compose hardreset, response, SRST and discovery/read

Added a permanent PCI/AHCI regression starting with an uninitialized device
and fresh PHY. It executes held COMRESET, actual negotiation/diagnostics,
response publication, engine restart, SRST control FISes, another diagnostic
response, IDENTIFY and an actual backing read. Four explicit response-I
combinations pass; UNKNOWN remains blocked, and BME still gates publication.
No production fix was required. Source-replayed ordering is not original
kernel execution or a timing test of the driver's SRST sleep. Full Windows
suite started after registration, with tests/source frozen. Read-only review
found no actionable defects. Original Link discovery remains pending.

Final full Windows suite completed with exit 0 and its final success marker
in `logs/native-suite-ahci-reset-chain.log` / `.exit`. Test and implementation
files stayed unchanged during validation. The new combined test is component
integration evidence, not execution of the original Link storage driver.


## Derive receive publication gates from PCI ownership

Added PCI/HBA receive entry points so the future serialized scheduler can
publish an existing response using actual command-register BME, rather than
supplying its own receive host state. HR defers; invalid ports reject; FRE,
FIFO ownership and IRQ synchronization stay in the shared device path. MSE
remains a register-decode gate, not a DMA prerequisite.

The combined reset test was changed first and failed to compile for the
missing API. It then passed with the new entry points, covering PCI BME,
FRE, MSE, invalid ports, empty FIFO and HR across four explicit I fixtures.
The full Windows suite was started with implementation/tests frozen. No
original-driver integration or endpoint interrupt-policy claim is made.

Read-only review found no actionable defects. Full native Windows suite
completed with exit 0 and final success marker in
`logs/native-suite-ahci-pci-receive.log` / `.exit`. Source/tests stayed
unchanged during verification. Original Link L1/L2/L3 remain unachieved.
