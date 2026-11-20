# SATA device reset implementation design

The device-layer SRST lifecycle is implemented in `vmm/src/ata_device.c`.
A separate internal D2H receiver now implements FIFO ownership and publication.
An internal reset-response helper now transfers completed diagnostic results to
that receiver. Engine/scheduler attachment and original guest reset acceptance
remain unimplemented.
Source provenance is in `ata-reset-source-inventory.json`. The full SATA 3.0
Gold PDF is now available locally, removing the previous document-access gap for
software reset. Physical Link controller identity remains unresolved.

## Verified transport requirements

SATA 3.0 section 11.3, pages 438–439: assertion, diagnostics, pending status and
idle are distinct phases. A command FIS cannot release asserted reset. Only the
control FIS clearing SRST does so. Diagnostics select success or failure status;
idle follows transmission. For a non-PACKET device, signature count/LBA-low are
1 and LBA-mid/high are 0. Successful diagnostics report error 1; failure permits
0 or 2–127. Status bits 6:4 are device-specific, not a universal ready constant.

Section 13.1.1, page 471: the host toggle interval does not establish a minimum
device-side FIS arrival interval. Do not reject back-to-back reset FISes.

## Planned ownership

`ata_device` should own the borrowed disk backend, selected capability profile,
device settings, reset phase and pending diagnostic result. AHCI should own its
registers, DMA buffers, command slots and interrupt state. Neither layer should
clear the other's state by zeroing an aggregate structure.

The device's command entry point must gate `ata_disk_execute` on lifecycle state.
While reset is asserted, command fields cannot reach disk I/O. The existing
`ahci_command` snapshot provides the command/control distinction and control byte.
An ordinary control write while idle must not manufacture a reset completion.

Reset work must initialize the modeled device and validate its actual backing
storage. Define these diagnostics explicitly for the virtual disk; do not claim
to reproduce a manufacturer's internal physical-drive self-test. A failure must
remain failure when constructing the pending result. This is separate from ATA
command I/O errors and HBA DMA faults.

Pending status must remain available until the controller accepts it. The device
API now distinguishes transport acceptance from later DMA publication (see
the integration correction below). Polling or reading a property must not consume
the result. A reset generation must invalidate old
pending work and acknowledgements, including after a new reset has reached the
same phase.

Select status/profile defaults explicitly as virtual-device choices. Do not label
them observed Link disk values. Capability advertising and IDENTIFY must agree
with these settings before guest attachment. Power-on, COMRESET and SRST need
separate settings-preservation policies.

## Tests required before attachment

- Feed the original driver's assert/deassert snapshots through the device layer;
  verify no disk operation occurs during assertion or pending diagnostics.
- Send a command FIS during assertion and confirm it cannot release reset.
- Exercise repeated assertion and immediate deassertion without a fabricated
  minimum device-side delay.
- Fail real backend validation and verify no success result is published.
- Delay status acceptance; repeated inspection must preserve the pending result.
- Reset with pending work, then reject stale completion/acknowledgement tokens.
- Verify each implemented setting's preservation independently from media data.
- Integrate signature/status publication with AHCI and run original guest
  discovery. Component state tests alone do not establish this final step.

The full controller and disk model remain incomplete. The next implementation
can use the recovered transport source directly instead of repeating PDF searches.

## Implemented device-layer subset

The explicit basic virtual-disk profile has 512-byte sectors, no volatile write
cache, and no advertised optional ATA settings. Its reset diagnostics validate
geometry and perform real first/last-sector backend reads. They do not scan all
media, probe write permission or reproduce a physical SSD's internal self-test.
Successful diagnostics select status `0x40` and error `0x01`; failure selects
status `0x00` and error `0x00`. These permitted values are profile choices, not
claims about the physical Link disk. A failed result cannot enable disk commands.

`ata_device_control` accepts decoded command/control classification and the
control byte, keeping it independent of AHCI. SRST assertion invalidates old
results; deassertion enables diagnostic execution. Command FISes during assertion
are held. Ordinary control writes do not fabricate a reset result. nIEN and the
driver's obsolete control bit are retained; IRQ behavior remains the future
transport's responsibility. Other control bits fail explicitly.

Diagnostic execution, status inspection and status acceptance are separate APIs.
Diagnostic failure is a completed diagnostic operation with a failed result.
Reads of that result do not consume it. The controller must accept transport
ownership before calling the acceptance API. Generation checks gate
diagnostics, acceptance and all device-layer disk operations. Exhausting the
generation counter rejects another assertion instead of wrapping.

Initialization starts unavailable and is only for a new object lifetime; it is
not a shortcut for power-on, COMRESET or resetting an existing instance. No new
device is attached to the VM. IDENTIFY, settings negotiation and protocol-specific
FIS completion remain required before original guest discovery.

## Controller integration correction (2026-11-18)

Published evidence establishes a boundary missing from the initial design.
[Intel AHCI 1.3.1](https://www.intel.com/content/dam/www/public/us/en/documents/technical-specifications/serial-ata-ahci-spec-rev1-3-1.pdf),
sections 5.3.2.3, 5.3.2.7-8 and 5.3.5.3, separates receive-FIFO acceptance from
guest-memory publication. With taskfile ownership, a stopped port can update
its signature while FRE is clear; posting is deferred. With BSY and DRQ both
clear, NDR:Accept instead acknowledges and ignores the FIS. Evaluate these
branches in the specified priority order.

Sections 5.3.6.1-4 distinguish reset-header processing, transmission and
clear-busy-on-R_OK from device diagnostic completion. Sections 5.3.8.1-8 separate
DMA, taskfile update, command completion, interrupt handling and conditional
signature update. Do not implement these as one unconditional completion write.

SATA 3.0 Gold section 10.3.5 specifies that the D2H FIS interrupt bit does not
depend on the received nIEN bit. Sections 10.5.2 and 11.3 distinguish successful
FIS transmission from requesting transmission. See the archived PDF and hashes
in [the source inventory](ata-reset-source-inventory.json). These statements do
not by themselves determine the reset response's interrupt bit; that decision
still needs the applicable application-layer interrupt rule.

### Implementation decision

Do not connect `ata_device_accept_reset` directly to a guest-memory write helper.
First implement controller-owned receive state with explicit ownership transfer.
The original API comment described a stricter temporary contract; the response
integration below replaces it with transport acceptance. The earlier research
pass did not itself change callers or behavior.

The controller should retain an immutable accepted response, its reset generation
and its publication phase. This is a proposed software representation, not a
claim that hardware uses these fields. A pending device result and an accepted
controller response must never both be independently deliverable. A failed DMA
must not silently become a successful publication or duplicate device transfer.
Its AHCI error mapping remains to be specified before attachment.

### Required integration tests

- Exercise the original driver's two control FISes: assertion transmission may
  complete while device diagnostics remain pending; deassertion must initiate
  the actual diagnostic lifecycle.
- Exercise a stopped port with receive disabled, then enable reception. Observe
  signature, taskfile and guest-memory effects separately, including retained
  response ownership between the two operations.
- Feed a response with neither BSY nor DRQ ownership and check that reception
  does not turn into an unsolicited taskfile update.
- Cover receive-buffer relocation, an invalid destination, a new reset between
  acceptance and publication, and duplicate acknowledgements. Assert no stale
  DMA and no fabricated success.
- Vary nIEN independently from the supplied FIS interrupt bit. Test port/global
  interrupt enables and acknowledgement only after their register semantics
  are implemented; do not infer reset interrupt policy from nIEN.

These are integration acceptance criteria. The device-layer suite alone does not
exercise AHCI receive ownership or DMA publication. Link guest discovery,
controller attachment and physical controller identity remain open.

## Implemented receiver subset

`vmm/src/ahci_receive.c` now owns a copied D2H response independently of the
sender. Its internal API distinguishes accepted, ignored, deferred, published,
rejected, busy, unsupported and DMA-fault outcomes. Acceptance is not a successful
guest-memory write. The stopped path retains the response until publication is
enabled. The running active-command path writes the received FIS and taskfile,
then performs the applicable PRDBC/CI, signature and interrupt-cause updates.
Fatal taskfile status retains command activity instead of retiring it as success.

Publication validates every required destination before changing guest RAM or
completion state. Invalid ranges remain explicit internal faults with the FIFO
retained. The owning HBA still needs real fault mapping. The substate accumulates
port interrupt causes; it does not drive a global interrupt line or implement
interrupt enable/acknowledgement registers. Unsupported modes are not accepted as
working hardware.

Tests inspect exact FIS bytes, DMA writes and preserved sentinels. They cover
stopped buffer relocation, old callbacks with a newer response pending, duplicate
publication, missing taskfile ownership, taskfile errors, retained BSY/DRQ,
signature fields, interrupt-cause accumulation, address-width behavior, invalid
and aliased buffers, and reserved input fields. The sender's input can change
after acceptance without altering the receiver's copied response.

This is an internal directly attached, non-NCQ device path, not a PCI-attached
AHCI controller. Engine lifecycle, reset response generation, power-on/COMRESET,
PIO IDENTIFY, interrupt delivery and original Link guest discovery remain work.
In particular, `ata_device_accept_reset` has not been connected or relaxed: the
new receiver must first be integrated with an evidence-backed reset FIS producer
and complete controller lifecycle. No reset interrupt bit has been invented.

## Host-to-device SRST integration

`ahci_control_transmit` connects a prepared control-FIS snapshot to the actual
`ata_device` reset transition and the receiver's port substate. The owner must
have selected the command on a running engine and established link quiescence;
this helper does not implement or bypass PHY initialization or SYNC escape.
Outstanding receive work produces BUSY until the owner drains or cancels it.

Accepted assertion invalidates old device and receiver generations independently.
Header R requests a later signature update. Transmission sets BSY; header C
clears BSY and the selected CI bit after actual control delivery. Neither action
runs diagnostics or creates a response. The byte accumulator starts at zero for
these no-data transfers, and unrelated CI bits remain intact. Deassertion without
C leaves completion pending for a real response. Ordinary control writes, command
FISes and unsupported header modes remain outside this helper's scope.

Tests build the original driver's two control snapshots, including its obsolete
control bit, and confirm the disk reaches diagnostics while the HBA still awaits
status. They inspect actual backing bytes, flag independence, nonzero slots,
generation exhaustion and failure without partial mutation. No direct call to
`ata_device_accept_reset` is used to make this sequence appear complete.

### Reset response evidence limit

Public archive follow-up (2026-11-19): a domain-wide CDX query located the
publisher's revision-4 and revision-0c PDF snapshots. Both downloaded payloads
match their archive SHA-1 digests; SHA-256, dates, sizes and URLs are recorded in
`ata-reset-source-inventory.json`. The returned revision-7 record is HTML, not
proof of an available final draft. The later official AST-2 download returned
403. No access restriction was bypassed.

Revision 4 (2010-06-23, 39 pages) supplies command mappings and reconciliation
notes, but no explicit SRST interrupt rule was found. Revision 0c's cover
(2005-06-16, 318 pages) conflicts with its revision-0b body footers. Its section
8.4 and Figure 99 distinguish diagnostic status and transmission without
assigning the I bit. Section 8.5 explicitly assigns I=1 for EXECUTE DEVICE
DIAGNOSTIC; that contrast does not prove I=0 for SRST. These historical drafts
therefore do not justify selecting a reset interrupt policy.

Keep UNKNOWN explicit. Repeating these same draft/archive searches is not a
next implementation step; proceed with independently specified HBA/discovery
work while retaining this unresolved application-layer contract.

SATA 3.0 Gold Appendix C confirms the distinction between device interrupt-pending
state and nIEN. Section 11.3 specifies reset status and transmission transitions
but does not explicitly assign the reset FIS I bit. Section 16.5.3's rule for a
port-multiplier control port is not evidence for an ordinary disk. Historical
parallel-ATA idle/INTRQ rules are likewise insufficient to claim a serial rule.
The later ATA8-AST revision 7 draft remains unavailable without a T13 account;
a Windows-native fetch of the corrected official URL also returned Access Denied.
No account was created and no outreach was performed.

Consequently, the reset response's interrupt policy remains unimplemented. The
conditional response serializer below requires an explicit application-layer
input; it does not resolve this research gap or establish end-to-end SRST or
guest discovery.

## Diagnostic response integration (2026-11-19)

`ata_device_reset_frame` serializes the current generation's completed diagnostic
result. `ahci_control_reset_response` transfers that response to the D2H receiver
and retires the device transmission only when the receiver returns ACCEPTED or
IGNORED. Receiver rejection/backpressure leaves the device result pending.
Guest RAM is untouched by this delivery; the receive owner later performs DMA.
The device may be idle while a host-owned response is still pending publication.
This corrects the earlier temporary requirement to wait for host DMA.

The application-layer interrupt state is an explicit required input. It is not
inferred from nIEN or hardcoded to zero based on the absence of an I=1 statement
in DSR2/DSR3. The applicable reset interrupt policy remains unresolved before
attachment. Tests supply both bit values as transport fixtures, not physical
Link observations or an established device interrupt policy.

The integration test uses actual SRST assertion/deassertion, backend diagnostics,
response delivery and D2H DMA publication. It checks both generation tokens,
duplicate and busy delivery, successful running completion, failed diagnostics,
stopped FIFO retention across disabled reception and DMA faults, and transport
acknowledgment without taskfile ownership. Failed diagnostics never set device
availability. The initial link failed for the absent response function.

The engine now owns diagnostic/response progress for its transmitted SRST
deassertions; see `link-ahci-boot-contract.md` for phase and generation tracking.
Remaining work includes a complete HBA event loop, reset cancellation across
all domains, PHY/COMRESET, complete PCI attachment and IDENTIFY.
This helper does not establish original Link driver discovery or root mounting.

Validation: final full native Windows suite passed exit 0, recorded in
`logs/native-suite-ahci-reset-response-final.log` and `.exit`. The earlier full
run also passed but predates the explicit interrupt-state input. Read-only
review found no blocking defect in the final implementation. An additional
same-nIEN/both-I-values encoding assertion passed in the separate focused run
(`logs/ahci-reset-response-focused.log` and `.exit`) after the final suite's
C-test phase; implementation remained unchanged. Tests also cover PIO
backpressure, rejection without mutation and stale publication after receiver
invalidation. This is component integration evidence only.

## Partial device-side COMRESET lifecycle

`ata_device_comreset` implements assertion, held state and deassertion for the
current non-SSP virtual device. SATA 3.0 section 11.1 supplies the DHR0–DHR3
sequence and diagnostic result fields; archived source hashes are in
`ata-reset-source-inventory.json`. A new assertion advances the device token,
removes availability and discards old diagnostic results. Reasserting an
already-held level is idempotent. A distinct hardware-reset phase prevents
control/SRST traffic from releasing it. Deassertion only enables diagnostics;
availability still requires actual backend checks and response acceptance.

The modeled transfer settings return to the existing defaults, and reverting
to defaults is disabled. This is the selected non-SSP profile's hardware-reset
behavior, separate from the SRST preservation policy. Basis: ACS-3 revision 5
sections 4.21, 7.45.15 and 7.45.17.7. SSP is not newly advertised or implemented.

The last accepted control-FIS byte is retained; the phase owns active reset
state. Hardware reset supersedes an asserted software reset (section 11.1),
and nIEN does not gate this device-side sequence (section 10.3.5 and Appendix C).
The initial conservative restriction on those fields was removed after checking
these rules; unknown control bits still fail atomically. This does not extend
the AHCI command dispatcher's currently limited nIEN support. The API is not
connected to AHCI reset completion. PHY/OOB signaling, negotiation, power-on,
the response interrupt policy and full COMRESET remain unfinished.

Tests cover stale release/diagnostics, held-state command rejection, repeated
assertion, canceled diagnostics/responses, default restoration under both
SRST policies, truncated backing media, nIEN, preemption of an asserted SRST,
unknown control bits and token overflow. The SRST-preemption case also verifies
an actual backend read with the new token after diagnostics and acceptance.

Validation: the absent-API test failed before implementation, and the nIEN
case failed against the initial conservative control restriction. The final
implementation passed focused tests and the full native Windows suite with
exit 0 (`logs/native-suite-ata-comreset-final.log` and `.exit`). The earlier
successful `native-suite-ata-comreset` run and `ata-comreset-focused` test
predate the nIEN/SRST refinement and are intermediate evidence only. Read-only
review found no actionable issue in either reviewed iteration. Original-image
regressions remained enabled; no Link storage-discovery gate was crossed.
# Additional official source: SATA 3.5

The complete [SATA 3.5 Gold specification](https://sata-io.org/system/files/specifications/SerialATA_Revision_3_5_Gold.pdf)
was retrieved successfully using curl_cffi with its Chrome TLS profile and
normal certificate verification. The prior failed download attempts remain
historical evidence, not the current source-availability status. The PDF is
10,627,220 bytes, 910 pages, dated July 1, 2020; SHA-256 and extracted-text hash
are in `ata-reset-source-inventory.json`.

Sections 11.2 (pages 575-577) and 11.4 (pages 584-586) confirm the reset,
diagnostics and signature-transmission sequence. Their signature tables do
not settle the ordinary disk endpoint's reset-response I bit. Section 16.5.3
(page 844) explicitly suppresses a reset interrupt for a **Port Multiplier
control port**; this is not sufficient to select an ordinary disk's I bit.
Parallel ATA INTRQ rules likewise do not independently establish that serial
endpoint contract. The model therefore retains the explicit unknown policy.

This later revision is a research reference, not evidence that Link implements
SATA 3.5. No production source changed and no suite was rerun for this source
acquisition. Use this preserved complete document for subsequent PHY/reset
research instead of repeating failed website fetches.


## Continuous held COMRESET prerequisite (2026-11-19)

The handshake and PHY now expose generation-checked reset-level controls at
serialized span boundaries. They apply only while a RESET train is still
transmitting; later reassertion requires the owner to restart the exchange.
The setter changes no modeled time, receiver history or generation. Restart
clears the hold state and invalidates old requests.

SATA 3.0 Gold section 7.5.1.2 (preserved text around line 12589, pages 312-313)
permits uninterrupted COMRESET while reset is asserted. Table 51 requires
at least six bursts and a multiple of six. At each held six-burst boundary,
the implementation uses the ordinary 480-UI idle interval instead of the
finite generator's negating gap. It wraps the transmitter position without
resetting the receiver. On release, the current group finishes and the final
quiet interval permits observed negation before COMINIT. This differs from
concatenating finite trains, which would repeatedly negate detection.
The later [published SATA 3.5 specification](https://sata-io.org/system/files/specifications/SerialATA_Revision_3_5_Gold.pdf)
also describes sustained COMRESET in section 7.7.1.3; no newer protocol feature
is imported into the Gen1 model.

Tests cover 36 release positions, continuous detector assertion across group
boundaries, exact time, no clocking by control writes, missing-wire failure,
stale requests, completed-train rejection, restart and overflow atomicity.
The PHY test holds two groups without readiness, then releases and completes
the ordinary timed reset/ALIGN negotiation. Existing finite reset timing is
unchanged. Read-only review found no actionable defect.

This is a prerequisite for port-control reset, not its integration. The future
PxSCTL owner must coordinate the ATA held-reset state, cancel stale commands,
apply the port-specific register reset domain and use actual PHY release to
permit diagnostics. This change does not select the reset-response interrupt
bit, implement hotplug or introduce MMIO handling. Arbitrary signal-loss
recovery remains outside the existing serialized handshake model.

Final validation: full native Windows suite exit 0, with its final success
marker preserved in `logs/native-suite-sata-held-reset.log` / `.exit`.
Implementation and tests were unchanged during the run. This remains
component evidence; original Link driver discovery and root mounting are
not established.
