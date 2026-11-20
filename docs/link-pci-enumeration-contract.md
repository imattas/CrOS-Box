# Link PCI enumeration prerequisites

Status: source audit, not guest execution. The current AHCI adapter is not an
enumeratable Intel function. CPU initialization remains a separate blocker.

The original kernel sources are pinned to
`4e8877d9fb53d62ccb8f1be73f3d11452f6fb495` in
`link-pci-enumeration-inventory.json`. Inspection found these requirements:

| Original source | Required behavior |
| --- | --- |
| `drivers/pci/probe.c`, `pci_setup_device` | Read header type and class/revision; select the header-specific discovery path. |
| Same, normal header | Read interrupt routing, probe six BARs and expansion ROM, read subsystem IDs. BAR5 support alone is insufficient. |
| `drivers/pci/msi.c`, `pci_enable_msi_block` / `msi_capability_init` | Discover MSI capability, configure message delivery, and disable INTx on the successful MSI path. |
| `drivers/ata/ahci.c`, probe | Try MSI unless prohibited; enable INTx on failure. This fallback is conditional, not evidence that hardware lacks MSI. |
| Same, `ahci_pci_reset_controller` | For Intel, read PCS at 92h and enable saved implemented ports when necessary. |

Intel's [326776-003 datasheet](https://www.intel.com/content/dam/www/public/us/en/documents/datasheets/7-series-chipset-pch-datasheet.pdf)
is now preserved locally with SHA-256
`558cbf7e82b9f5ae2dfd366ce9e26b1edb646bc93e3a102be4a6d3799e60fded`.
The publisher returned HTTP 200 through curl_cffi. This supersedes the earlier
local-download failure; extraction used pypdf, not visual table verification.

The documented AHCI-mode capability chain begins at 80h (MSI), then 70h
(power management). PCI Status defaults to 02B0h and reports interrupt status
independently of PCI interrupt-disable. In D3hot, configuration remains
accessible while memory/I/O decoding and interrupts are blocked. MAP determines
mode and controller port allocation; PCS enables are separate from device
presence and should be established before OS handoff. See sections 14.1.4,
14.1.19, 14.1.27-35.

The next controller work must therefore integrate a coherent PCI function,
capability handling, interrupt delivery and PCS-owned link lifecycle. Do not
copy the Intel ID onto the current AHCI-only adapter, omit documented
capabilities to force fallback, or report MSI enabled without delivering its
messages. A fixed post-firmware mode needs explicit provenance and reset
boundaries. Subsystem IDs and actual Link silicon revision remain unmeasured;
the documented C1 revision is not a physical observation.

No production code or original images changed. No new driver binding, disk
discovery, root mount or full-suite result is claimed by this audit.

## WHP interrupt delivery prerequisite

`vmm/tools/whp_apic_delivery_probe.c` tests the backend mechanism needed before
MSI may be advertised. Microsoft's
[WHvRequestInterrupt API](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvrequestinterrupt)
accepts a destination, vector, delivery type and trigger mode. API success alone
is insufficient: this probe requires the synthetic guest's interrupt handler
to execute, write its counter, send APIC EOI and return through IRETD.

The guest enables the virtual xAPIC, sets TPR to zero and reads its APIC ID.
The host requests fixed, physical, edge-triggered vector 40h at that observed
destination. With IF clear, the guest records a handler count of zero. After
STI it handles the pending request; a second request must produce count two
and leave the original stack restored. Exact OUT markers and RIPs constrain
the observed execution boundaries. No PIC, supplied counter values or
PendingEvent injection is used.

Two runs on 2026-11-20 UTC completed with counts 0, 1, 2 at RIPs 1020h, 1039h,
1047h, and an IF-clear count of zero. In the `--no-eoi` negative control the
first interrupt completed, but the second completion was not observed before
a three-second external timeout. This bounded observation is consistent with
the first vector remaining in service; it is not an indefinitely observed
hardware guarantee. Invalid/extra arguments were rejected before VP creation.
Exact output, source/executable hashes and timestamps are recorded in
`logs/whp-apic-delivery-probe.json`.

Reproduce the positive case:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror -Ivmm/include vmm/tools/whp_apic_delivery_probe.c vmm/src/msi_message.c -lwinhvplatform -o vmm/build/whp-apic-delivery-probe.exe
if ($LASTEXITCODE -ne 0) { throw 'APIC probe build failed' }
python -c "import subprocess; subprocess.run(['vmm/build/whp-apic-delivery-probe.exe'],check=True,timeout=10)"
```

This establishes synthetic backend delivery only. It does not decode an MSI
address/data pair, model MSI enable/disable or AHCI event/rearm rules, deliver
to an original ChromeOS driver, or provide the missing PCI function. Those
remain required before MSI capability advertisement. No production code changed;
the full Windows suite was not rerun for this standalone probe.

## Partial MSI message decoding

The shared `msi_message_decode` now handles fixed, physical-unicast,
edge-triggered compatibility messages. The basis is Intel
[SDM Volume 3A, sections 10.11.1-2](https://www.intel.cn/content/dam/www/public/us/en/documents/manuals/64-ia-32-architectures-software-developer-vol-3a-part-1-manual.pdf),
Figures 10-24/25: address prefix FEEh, destination bits 19:12, vector bits 7:0,
and an ignored Level bit for edge messages. The accepted vector range is
10h-FEh. Logical, redirected, broadcast, remapped, level-triggered and
non-fixed messages remain unsupported; reserved nonzero forms also stop
rather than being coerced. These stops are emulator limitations, not claims
that every rejected message is architecturally invalid.

Decoding has no delivery side effects and leaves output untouched on failure.
The owner must check destination existence and deliver the request. The native
WHP probe now decodes a synthetic 32-bit address/data pair before making its
real interrupt request; it still requires the guest handler, IF masking, EOI
and restored stack observations. This supersedes the earlier probe's manually
filled destination/vector fields, not its original recorded run.

Permanent unit coverage checks 121,890 destination/vector/Level combinations
and unsupported forms. The missing-header test failed before implementation;
the decoder and integrated delivery probe then passed. Both the positive
delivery and bounded missing-EOI control are now in `test-windows.ps1`.
This does not implement MSI capability registers, enable/disable transitions,
AHCI event/rearm semantics or original-driver integration. The PCI capability
must not be advertised on this evidence alone.

Validation: read-only review found no actionable issues. The full native
Windows suite rebuilt the decoder and probe and completed with exit 0 in
`logs/native-suite-msi-message.log` / `.exit`, including its final success
marker. Wrapper process 7636 was confirmed terminal. The log records all
121,890 decoder cases, counts 0/1/2 in the guest, and the bounded missing-EOI
control. Source and tests stayed unchanged during that run.

## Single-message event ownership

The locally pinned [AHCI 1.3.1 specification](https://www.intel.com/content/dam/www/public/us/en/documents/technical-specifications/serial-ata-ahci-spec-rev1-3-1.pdf)
section 10.7.2.1/Figure 22 requires messages for IS changes whose result is
nonzero, including adding a port or clearing only part of IS. Clearing all IS
bits generates none. Section 10.7.1 makes GHC.IE the global mask; port causes
still latch while masked. Global acknowledgment can be followed by reassertion
from an uncleared port cause. These are single-message rules, distinct from
section 10.7.2.2's per-port multi-message rules. Source/extraction hashes and
tool versions are in `ahci-msi-source-inventory.json`.

The host-only `probe_ahci_interrupt_transitions.c` exercises the current shared
interrupt owner with synthetic port causes. Its observed IS sequence is
0, 1, 3, 2, 0; the pin remains asserted across 1, 3, 2. A global-only clear
with an uncleared port cause returns IS=1 before and after. The existing
`ahci_interrupt_ack_global` performs a clear then synchronization internally.
Consequently, neither a Boolean pin-edge detector nor polling final snapshots
is a sufficient event source. The implementation must retain those mutations
at their owner and keep delivery acknowledgment separate from status clearing.

Reproduce with `clang -std=c17 -O2 -Wall -Wextra -Werror -Ivmm/include
vmm/tools/probe_ahci_interrupt_transitions.c vmm/src/ahci_interrupt.c -o
vmm/build/probe-ahci-interrupt-transitions.exe`, then run the executable.
Compilation and execution exited 0; output is in
`logs/ahci-interrupt-transitions.log`. This probe generates no MSI and executes
no original guest. Production code is unchanged; no full suite was rerun.

## IS transition notifications

`ahci_interrupt_observe` now binds one synchronous observer before port enables
or global status become active. The observer receives the old/new IS values
and a SYNC, ACK or RESET reason after the status commit. No-op updates produce
no notification. Binding survives HBA reset, whose global status clear now
uses the same owner. Existing pin-state semantics remain unchanged.

The observer is not a delivery acknowledgment. Its owner must manage errors,
MSI/GHC masking, mode changes, message state and eventual delivery. Callbacks
must not re-enter or mutate the controller; their context must remain valid.
No PCI capability or production delivery route has been attached.

Permanent interrupt tests verify that an actual successful D2H publication
precedes the first transition; failed DMA produces none. They also check
1->0->1 acknowledgment/reassertion, 1->3->2 while pin output stays asserted,
no-op suppression and reset notification. The tests initially failed to compile
before the observer API existed, then passed with the implementation. Read-only
review found no actionable issues.

The updated host probe records all seven transitions, including the internal
clear/reassert pair, in `logs/ahci-interrupt-observer.log`. Compilation and
execution exited 0. This supersedes the earlier final-snapshot-only probe;
it still does not generate MSI messages or execute the original Link driver.

Validation: the full native Windows suite rebuilt and tested this change and
completed with exit 0 in `logs/native-suite-ahci-interrupt-observer.log` /
`.exit`, including its final success marker. Wrapper process 14104 was confirmed
terminal. This is component and existing-regression evidence; Link controller
binding, disk discovery and root mounting remain unproven.

## IS observer to WHP delivery experiment

`vmm/tools/whp_ahci_msi_probe.c` connects the shared AHCI interrupt observer
through the existing MSI decoder to `WHvRequestInterrupt`. This is a fixed
single-message, enabled fixture with synthetic port causes and a synthetic
32-bit guest. It implements no PCI capability, mask/mode transition, disk
transaction or original-driver attachment.

The seven IS transitions 0->1->3->2->0->1->0->1 must submit exactly five
messages. The guest's vector-40h handler increments its own counter and writes
APIC EOI; six host-visible checkpoints require counts 0 through 5. The first
message is submitted while IF is clear, and the guest checks that its handler
has not run before STI. Completion also checks the restored stack pointer.
Global clear-to-zero and no-op sync/ack must submit no message. The last
clear/reassert is produced inside the shared global-ack operation.

`--no-eoi` is the negative control: checkpoint 2 must be reached, but checkpoint
3 must not appear before the external three-second timeout. Both paths are
registered in `test-windows.ps1`; the positive run is bounded to ten seconds.
The focused build/run exited 0 and reached count 5, recorded in
`logs/whp-ahci-msi-probe.log`. The evidence collector now hashes the source,
executable and full-suite log/exit artifacts.

This establishes a path from observed AHCI status mutations to execution of a
synthetic guest handler. It does not establish guest-generated AHCI I/O, Link
controller discovery, or production MSI enable/disable and delivery lifecycle.

Validation: read-only review found no actionable issues. The full native
Windows suite completed with exit 0 and its final success marker in
`logs/native-suite-ahci-msi-delivery.log` / `.exit`; wrapper process 7344 was
confirmed terminal. The log records checkpoint 6 with count 5 and the passing
bounded missing-EOI control. Probe and suite sources stayed unchanged during
the run. L1/L2/L3 remain unproven.

## PCI MSI configuration lifecycle: original-source ordering

The source audit in `link-msi-lifecycle-inventory.json` fixes the next integration
contract to Intel 326776-003 sections 14.1.30-33 and AHCI 1.3.1 section 10.4.3.
The Intel MSI capability is at 80h (read-only 7005h), control at 82h, 32-bit
address at 84h and 16-bit data at 88h. Control supports one 32-bit message;
MME is read-only zero, and no per-vector masking capability is advertised.
Address bits 1:0 are reserved; the remaining address bits and all data bits
are software-programmable. Unsupported routing must fail at delivery, not
silently alter register readback into a supported destination/vector.

The pinned original `msi_capability_init` disables MSI before setup. Its
`__write_msi_msg` programs the control word, address DWORD and data word for
this 32-bit format. On success it disables INTx, then enables MSI. Thus PCI
CMD.ID cannot be reused as an MSI gate. `ahci_init_controller` subsequently
initializes each port, clears SError and port interrupt status, acknowledges
the global port bit, and finally sets GHC.IE. This is source ordering, not an
observed transaction trace or proof that every initialization path is quiet.

AHCI HBA reset must preserve PCI MSI enable/address/data: section 10.4.3
explicitly preserves configuration space while resetting GHC.IE and IS.
Consequently PCI MSI configuration belongs outside the HBA reset domain.
An IS RESET notification is not a request to erase that configuration.

The next integration should attach configuration and message routing at the
PCI owner, retain IS transitions at the shared interrupt owner, and derive
GHC.IE from the HBA. Validate original-source programming order, partial-width
config access, read-only fields, INTx exclusion in MSI mode, HR preservation,
and successful guest-handler delivery from an actual AHCI completion.
Do not expose an enumeratable capability until routing errors are propagated
and pending-status behavior on enable/mode changes is resolved. The sources
inspected here do not explicitly settle that latter behavior; no guessed
pending-message policy was implemented. The local specification extraction
and original source hashes are pinned in the inventory. No production code
changed and no new full suite or Link discovery result is claimed.

## Optional PCI adapter MSI routing

The existing AHCI-only PCI adapter now optionally binds an MSI sink before IRQ
activity. It exposes the documented 80h-89h single-message register subset,
including aligned byte/word/DWORD accesses, read-only fields and address
alignment. Capability-list discovery, PM at 70h, complete Intel identity and
runtime attachment remain unsupported; this is not an enumeratable HM75.
The sink accepts raw address/data and must validate the route and actually
submit the interrupt. The adapter excludes INTx while MSI is enabled and uses
the shared IS observer, gated by GHC.IE, to send messages. CMD.ID does not mask
MSI. PCI configuration survives guest GHC.HR and its scheduled completion.

Mode changes with pending IS, unmasking pending IS and message changes while
MSI is enabled return UNSUPPORTED without applying the requested change.
An event requiring MSI while BME is clear stops explicitly; deferred-message
behavior is not implemented. A rejected sink submission also latches a host
fault. Neither case manufactures guest interrupt delivery or retries I/O.
Writes report DELIVERY_FAILED; step reports STOP; receive reports REJECTED;
`ahci_pci_msi_failed` identifies the delivery fault, including after direct HBA
scheduler calls. Diagnostic reads remain available. A fault can follow already
committed DMA/media effects, so the owner must stop rather than replay. Fault
recovery requires teardown; guest reset cannot conceal it.

The new permanent PCI MSI test first failed to compile before the API existed.
It now passes with real command-table/PRDT-backed reads through the PCI adapter,
verifying payload and configured sink messages, MSI/INTx exclusion, masked
status acknowledgments, pending-mode rejection, partial configuration accesses,
HR preservation, and sink failure after committed read completion. Separate
cases cover failure during a global-status operation and an event with BME
clear. This validates the adapter-to-sink path; the earlier WHP experiment
validates a separate fixed observer-to-guest path. They have not yet been
combined into a PCI-programmed WHP storage integration test or Link boot.

Validation: read-only review found no actionable issues. Full native Windows
regressions completed with exit 0 and their final success marker in
`logs/native-suite-ahci-pci-msi.log` / `.exit`; wrapper process 2808 was
confirmed terminal. Implementation and tests stayed unchanged during the run.
This does not establish original Link controller binding, disk discovery or
root mounting.

## Guest-programmed PCI MSI with AHCI disk reads under WHP

`test_whp_ahci.c` now combines the shared PCI/AHCI adapter and WHP MSI delivery.
Its synthetic guest reads its APIC ID, builds the message address, programs
MSI control/address/data through CF8/CFC, disables INTx, and enables MSI. It
constructs the command header, command table and PRDT in guest RAM. A queued
read remains incomplete until the guest enables PCI bus mastering. The shared
AHCI model reads the backing file, publishes payload/PRDBC/D2H and changes IS;
the PCI MSI sink decodes the configured address/data and calls
`WHvRequestInterrupt`. The guest handler reads and acknowledges PxIS/IS, writes
APIC EOI, and returns. The guest then submits a second read and waits for its
second handler invocation. No PIC or PendingEvent injection is used in MSI mode.

Assertions require two actual completions and two submissions, handler count 2,
no INTx assertion, no handler before STI, expected payload/PRDBC/D2H, cleared
interrupt causes and restored stack. An invalid-PRDT MSI case requires an
explicit stop, no payload write, no completion and no MSI. Existing polling,
invalid-PRDT and PIC tests remain. The guest's PCI configuration helper now
uses the correct CFC byte offset for the MSI control word at 82h.

The `--msi-no-eoi` control omits only the guest handler's APIC EOI. It must
reach the second MSI submission with handler count 1, then fail to complete
within an external three-second timeout. Both the positive cases (15-second
bound) and negative control are in the permanent Windows suite. Focused runs
passed; logs are `logs/whp-ahci-configured-msi.log` and
`logs/whp-ahci-configured-msi-no-eoi.log`.

This is synthetic guest integration of PCI programming, AHCI read completion
and MSI delivery. It does not execute the original Link driver, enumerate a
complete HM75 identity, establish its PHY/reset profile, or resolve Link's
early CPU prerequisite. L1/L2/L3 remain unproven.

Validation: read-only review found no actionable issues. The full native
Windows suite completed with exit 0 and its final success marker in
`logs/native-suite-whp-ahci-configured-msi.log` / `.exit`. Wrapper process
14252 was confirmed terminal. The log records two completions/two MSI
submissions in the successful case, zero in the invalid-PRDT case, and the
passing bounded missing-EOI control. Test/suite sources stayed unchanged
during the run. This is not original Link driver discovery.

## Subsystem identity: published policy and original static data

The pinned published Link device tree at coreboot
`4bef46f6aa2be4e5ede97541673685ff6e1c3795` assigns `1ae0:c000` at the PCI domain
with inheritance. Its sconfig implementation applies inherited IDs to child
devices; `pci_dev_enable_resources` passes their fields to `set_subsystem`;
the SATA implementation writes the supplied nonzero pair at offset 2Ch.
This is a complete source path for that revision, not the selected firmware's
unavailable embedded revision `277622db171f0cec82dc7beec437111896730d41`.

Read-only inspection of the original AP image provides corroborating data.
Its CBFS entry `fallback/coreboot_ram` at image offset 727680h decompresses to
260232 bytes (load address 100000h). Interpreting its static data with the
published 32-bit device layout identifies the enabled SATA record at 13EFECh,
path type PCI and devfn FAh, containing subsystem fields `1ae0:c000`. Checks
validate its domain/bus backlinks, sibling topology, path fields, flags and
pointer bounds across the PCI siblings. This is stronger than an isolated
byte-pattern hit, but the layout source revision remains different.

Reproduce with `python vmm/tools/inspect_link_static_pci.py`. It pins the input
and expanded-stage hashes and rejects changed or truncated images. Output is
`logs/link-static-pci-identity.json`; source hashes and extraction details are
in `link-subsystem-source-inventory.json`. The tool does not modify firmware.
This establishes a source-supported static identity candidate in the original
binary, not execution of the write or physical PCI readback. Silicon revision
and full controller identity/semantics remain unresolved. No emulator identity
was changed, and no full device suite was rerun for this read-only inspection.

## Original-binary subsystem write path

`inspect_link_subsystem_code.py` now reproduces static disassembly from the
same hash-pinned original AP image. The original driver's descriptor at
117C6Ch associates Intel 8086h and a device list containing 1E03h with operations
at 11F5B0h. Those operations point to resource enable at 10D7C0h and PCI
operations at 11F5E0h; the latter selects subsystem callback 105239h.

The original resource-enable instructions load the subsystem fields at device
offsets 24h and 26h and call that callback. On its nonzero-ID path, the callback
shifts the device ID by 16, combines the vendor ID, sets configuration offset
2Ch, and tail-calls the DWORD config-write helper at 10ED08h. That helper
passes the devfn and upstream bus number to its PCI bus write operation.
Together with the original SATA static record, this corroborates intended
programming of C0001AE0h at 2Ch under normal enumeration/resource enabling.
This is an inference from original data and instructions, not a claim that
firmware execution has reached the write or that physical readback was observed.

Reproduce with `python vmm/tools/inspect_link_subsystem_code.py` (uses the
already-installed Capstone decoder). The report
`logs/link-subsystem-write-path.json` records decoder version, raw instruction
bytes, block hashes, pointers and decoded instructions. The script verifies
both full image/stage hashes and the key instruction sequence before reporting.
No guest binary or device behavior changed, so no full device suite was rerun.
Silicon revision and complete PCI/controller integration remain open.

## Original callback execution under WHP

The bounded `whp_link_subsystem_probe.c` now executes original firmware bytes
at callback entry 105239h, with the original static device at 13EFECh and
subsystem arguments read from that record. The original decompressed stage is
mapped unchanged at 100000h. A synthetic external stack and HLT return sentinel
isolate the call; no original code/data is patched, no resource-enumeration
success is fabricated, and no callback/helper is replaced by a host function.
The original callback and PCI helpers emit OUT DWORD CF8=8000FA2Ch followed by
CFC=C0001AE0h and return. Any I/O read, different port/value/width, or unexpected
exit fails. Completion requires restored stack and RBX, the observed post-HLT
RIP, and a byte-for-byte comparison of the whole initialized original stage.

The first focused run exposed a harness mistake: WHP reports HLT with RIP after
the instruction (8001h), while the check expected 8000h. Correcting only that
check produced exit 0. `test_link_subsystem_callback.py` regenerates the stage
from the hash-pinned original AP image, validates its hash, runs the probe with
a ten-second external timeout, and records source/executable/output hashes in
`logs/whp-link-subsystem-probe.json`. The focused run passed. The probe is now
compiled and run by the full Windows suite.

This independently confirms the original callback's emitted configuration
write using its original data. It does not establish device readback, complete
PCI enumeration, execution from reset, firmware-managed kernel handoff, or a
booted Link kernel. It supplies a stronger basis for the intended subsystem
pair; silicon revision and the rest of the PCI profile remain separate work.

Validation: the full native suite completed with exit 0 and its final success
marker in `logs/native-suite-link-subsystem-callback.log` / `.exit`; wrapper
4100 was confirmed terminal. The C execution probe stayed unchanged. Review
found stale-success reporting on failed reruns; the Python runner was refined
after the suite had executed that test. Injected timeout/launch-failure checks
verified that old success is invalidated and partial timeout output is kept.
Delta review found no remaining issue. After suite completion the final runner
executed the original callback again with exit 0 and regenerated its report.
The reporting-only refinement has focused validation, not a second full-suite
run. No firmware-to-kernel handoff or physical readback claim is made.
