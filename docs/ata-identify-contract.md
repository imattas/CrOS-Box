# ATA discovery capability contract — unfinished

## AHCI reset-default policy selection

The EFh command path now accepts the already-modeled 66h/CCh SET FEATURES
subcommands with zero count and LBA. It passes the selected feature to the ATA
device instead of hard-coding transfer-mode feature 03h. Other features and
unimplemented field combinations still stop explicitly. The basis is pinned
ACS-3 section 7.45.15: 66h preserves settings across SRST; CCh permits restoring
defaults. The existing virtual-device policy chooses restoration when enabled.

Selection uses the existing copied-device transaction: current modes are not
reset by the command, and the new policy commits only after validated response
publication. Completion has normal D2H status, zero PRDBC, retired CI and DHRS.
COMRESET semantics remain separate and unchanged.

The PCI regression issues both commands, checks completion and the unchanged
current transfer mode, rejects an overlapping FIS buffer without modifying
device/receiver/RAM, and applies actual SRST to a copy of the selected device
state to distinguish restoration from preservation. It also checks that the
other port's policy remains unchanged. The initial command-completion assertion
failed before dispatch support and passed afterward. This is command-path
coverage, not original Link driver discovery or complete ATA compliance.

Independent review found no actionable correctness issues. The full native
Windows suite passed with exit 0 in `logs/native-suite-ahci-reset-policy.log`
and `.exit`, including original-image and installed-root regressions. No
production code changed during that run.

## Multiple-sector PIO and mode state

The virtual device now has a multiple-sector setting with an explicit maximum
of 16 sectors. Supported enabled counts are 1, 2, 4, 8 and 16; count zero
disables MULTIPLE processing. These are virtual-disk choices permitted by the
pinned ACS-3 sections 7.46 and 7.12.7.21, not measured SanDisk properties.
Invalid counts leave state unchanged and produce ABRT through SET MULTIPLE
MODE C6h. Settings commit only after successful response publication.

Initialization chooses zero. SRST preserves the setting when reverting to
defaults is disabled, and restores zero when enabled (7.45.15). The implemented
non-SSP COMRESET restores zero; no settings-preservation feature is advertised
(4.21/Table 17). Stale requests and unavailable devices cannot change it.

READ MULTIPLE EXT 29h, WRITE MULTIPLE EXT 39h and WRITE MULTIPLE FUA EXT CEh
now use the negotiated size for each PIO setup/data block. The final partial
block uses only the remaining sectors. Disabled multiple mode emits a taskfile
ABRT without payload DMA. Reads finish via final PIO E_Status; writes and FUA
writes use the existing actual backend write/flush followed by final D2H.
General media-error taskfiles and partial-backend-error recovery remain
unfinished: such failures stop explicitly, preserving already observed PIO
progress rather than inventing successful completion.

Tests cover supported counts, invalid/stale requests, both SRST policies,
COMRESET, disabled-command ABRT, full/final-partial blocks and actual data for
all three extended opcodes. PCI tests execute C6h enable/disable and check state,
FIS, retirement and interrupts. The initial missing-API compilation failed;
focused tests passed after implementation. Independent review found no
correctness issues. IDENTIFY generation and original Link disk discovery remain
unimplemented; these components alone do not authorize a compliance claim.

Full native Windows validation passed with exit 0 in
`logs/native-suite-ahci-multiple.log` and `.exit`. Only an explanatory source
comment changed after the suite began; executable behavior and tests remained
unchanged throughout the run.

## WRITE DMA FUA EXT

The pinned ACS-3 revision 5 section 4.4 includes WRITE DMA FUA EXT (3Dh) in
the required 48-bit command set. Section 7.60 requires persistence before
command completion. The scheduler and shared DMA dispatcher now route 3Dh
through the same 48-bit address/count validation and W=1 checks as WRITE DMA
EXT. The file-backed executor writes and requests a backend flush before
reporting success. It does not implement a separate volatile device cache.

The persistence boundary is the host filesystem/device flush contract
(`_commit` on Windows, `fsync` on POSIX). This is not a physical power-loss
test or proof that the host's hardware honors every flush. A failed write or
flush yields an explicit backend stop without guest completion; already
written media bytes are not rolled back. ATA error-FIS mapping is still absent.

The PCI test clears old interrupt causes, submits 3Dh, verifies failed backend
isolation, then verifies changed file bytes, PRDBC, CI retirement and normal
FIS/interrupt publication. A test-only second compilation of the executor
replaces only the flush call: the actual file write succeeds, the injected
flush fails, and the executor returns IO with zero completed bytes. This checks
failure after a media change without adding fault hooks to production code.
The ordinary executor is then checked with a real successful flush.

Initial PCI assertions failed on the unsupported opcode; focused tests pass
after implementation. This supplies one prerequisite for future IDENTIFY
reporting, not the complete 48-bit feature set or original Link disk discovery.

Independent review found no actionable issue. Full native Windows validation
passed with exit 0 in `logs/native-suite-ahci-fua.log` and `.exit`, using the
final implementation and tests. The existing original-image regressions stayed
enabled; no production code changed during the run.

## Original Link small-request DMA dependency

The pinned `downloads/link-drivers-ata-libata-core.c` selects LBA28 in
`ata_build_rw_tf` whenever `lba_28_ok(block, n_block)` succeeds, even if the
device also supports LBA48. `ata_rwcmd_protocol` then selects ordinary DMA
commands for a non-NCQ, non-PIO request. Advertising LBA48 alone would therefore
not make the previous EXT-only dispatcher sufficient for reading the disk's GPT.

READ DMA C8h and WRITE DMA CAh now share the validated scatter/gather and
completion path with their EXT counterparts. Their decoded executor uses a
28-bit range and an eight-bit count, with zero meaning 256 sectors, following
the pinned ACS-3 sections 7.21 and 7.58. The SATA taskfile address uses the low
three LBA bytes plus the low DEVICE nibble. Nonzero upper taskfile bytes remain
explicitly unsupported by this subset; they are not silently truncated.

The command scheduler routes both opcodes. Reads fetch actual backend bytes;
writes and backend flush finish before the normal completion is published.
The existing alias, generation, direction, DMA and interrupt checks remain in
force. ATA error taskfile mapping remains unfinished; a backend failure stops
explicitly rather than fabricating successful completion.

Focused tests cover actual read/write payloads, rejection of a high LBA nibble
that would otherwise alias a small disk, a 128 KiB zero-count transfer, invalid
upper count and wrong header direction. The PCI test exercises a C8h port
alongside an EXT port and routes CAh through the command scheduler. Initial
missing-API compilation failed; focused builds and executions passed. These
tests do not establish original-kernel storage discovery or complete IDENTIFY.

Read-only review found no correctness issues. The full native Windows suite
passed with exit 0 in `logs/native-suite-ahci-dma28.log` and `.exit`; no
production changes were made during the run.

## SATA nIEN handling

The implemented DMA, PIO and non-data command paths now ignore nIEN in both
received command FISes and the last stored control-FIS byte. SATA 3.0 sections
10.3.4–10.3.5 and Appendix C specify that nIEN does not gate the SATA device's
interrupt-pending state. The pinned source is listed in
`ata-reset-source-inventory.json`. This supersedes historical notes below that
describe nIEN as unsupported.

Normal data transfer and status publication still occur; D2H/PIO interrupt
fields, AHCI causes, PxIE/GHC.IE and PCI interrupt-disable keep their separate
roles. Ignoring the bit does not rewrite the last control-FIS snapshot.
Command FISes asserting SRST or unknown control bits remain unsupported.

The DMA regression exercises all four combinations of stored/incoming nIEN,
checking actual media bytes, completion FIS, CI retirement and interrupt causes.
The PCI regression retains nIEN while exercising VERIFY, SET FEATURES success
and ABRT, DMA write, flush and PIO input/output. Its existing failure and reset
checks remain active. Initial new assertions failed on the old rejection;
focused tests passed after the fix. Independent read-only review found no
actionable issue. This does not establish original Link driver integration.

Full native Windows validation passed with exit 0 in
`logs/native-suite-ahci-nien.log` and `.exit`, including the preserved original
images and installed dm-verity regressions. No production source changed
during that run.

The PIO input transport can now carry device data. It does not yet produce an
IDENTIFY response, and no original Link kernel has discovered this disk.

Reference: [T13/2161-D revision 5, ACS-3 working draft](https://read.seas.harvard.edu/cs161/2024/pdf/ata-atapi-8.pdf),
2013-10-28, sections 4.2, 4.4 and 7.12. Local bytes, title discrepancy and SHA-256
are recorded in `ata-reset-source-inventory.json`. This later draft is an explicit
research reference, not evidence of the physical Link SSD's compliance version.

IDENTIFY returns 512 bytes. The 48-bit feature entails more than READ/WRITE DMA
EXT and FLUSH CACHE EXT: its required command set also includes PIO, multiple,
verify and FUA operations. Word 80 makes a version-compliance claim; word 76 can
make a SATA-compliance claim. Those fields cannot be selected simply to steer
Linux into a convenient code path.

Current implementation has DMA EXT reads/writes, READ SECTORS EXT input,
READ VERIFY and flush paths. It lacks an IDENTIFY data producer and
the complete command set for a selected compliance profile. No capability bits
or physical SSD model/serial strings have been invented to hide these gaps.

The pinned Link `ata_dev_read_id` path uses PIO, validates device type, and may
request INITIALIZE DEVICE PARAMETERS for a reported version before ATA-4 or
missing LBA support. Therefore a blank version/capability block is not a valid
shortcut either. `ahci_qc_fill_rtf` consumes PIO E_Status from the received PIO
setup FIS. Source revision and hashes are in `link-ahci-boot-contract.md`.

Before attachment, select an explicit virtual disk contract, inventory its
required commands and mutable settings, then implement those behaviors and reset
rules together with IDENTIFY reporting. Derive capacity from the actual backend;
advertise no NCQ, caching, power-management or other optional feature until its
behavior exists. Keep this virtual disk identity distinct from the observed
SanDisk i100 and keep HM75 controller identity separate from disk capabilities.

## READ VERIFY executor (2026-11-19)

The decoded ATA executor now implements the backing-read operation for 40h
and 42h. ACS-3 revision 5 sections 7.32–7.33 define these non-data commands:
40h uses a 28-bit address and an eight-bit count (zero means 256 sectors);
42h uses a 48-bit address and a sixteen-bit count (zero means 65,536 sectors).
Both read the requested range without transferring its data to the host.

The executor validates the entire logical range before reading, then reads
every backing byte using a bounded scratch buffer. A missing final sector or
backend error returns an internal I/O failure, with zero bytes transferred.
The PRDT is not accessed, and neither guest RAM nor disk contents are changed.
This is file-backed verification; physical-media ECC is outside this backend.

Tests cover both command forms, zero-count expansion, count/address overflow,
read-only media, unchanged guest buffers, truncated backing data and closed
descriptors. The new success assertion first failed on the unsupported command.
Validation artifacts are `logs/native-suite-ata-verify.log` and `.exit`.
ATA error taskfile construction (including failure LBA/count) and coherent
IDENTIFY remain unfinished. The subsequent 42h dispatcher below supplies its
successful normal completion; other non-data dispatch remains unfinished. No
new capability bit or compliance version is advertised by this executor change.

## READ VERIFY EXT controller integration (2026-11-19)

`ahci_nondata` consumes the scheduler's prepared command snapshot for 42h.
After validating command fields, empty PRDT and disjoint completion buffers,
it executes the real backing read and publishes the normal extended D2H FIS
(ACS-3 7.33.4/table 211). The receive owner clears CI, writes zero PRDBC and
latches DHRS; the existing port/HBA owner synchronizes the interrupt source.
There is no payload DMA or descriptor-completion interrupt. Ordinary engine,
link, bus-master and generation gates remain in force. The dispatch result
enum retains its historical `AHCI_DMA_READ_` prefix but now also describes this
non-data path; that name is not a claim of transferred data.

Unsupported fields, PRDTs, nIEN, invalid completion mapping and failed backend
reads remain explicit emulator stops without command retirement or invented
successful completion. ATA error-FIS mapping is still absent. The 28-bit 40h
executor is not yet reachable through this dispatcher.

The PCI integration test now submits 42h through relocated MMIO and verifies
its normal FIS, PRDBC, CI and interrupt behavior. Negative cases preserve guest
RAM and receiver state, including a backing file shorter than the reported
range and a FIS buffer aliasing command headers. A payload sentinel distinct
from disk contents detects unintended DMA. Full-suite artifacts:
`logs/native-suite-ahci-nondata.log` and `.exit`. Review caught an incorrect test
acknowledgment (PxIE instead of PxIS), which could reuse a stale cause. The
corrected test proves port/global causes start clear, remain clear on rejection,
and assert on success. This correction and the distinct payload sentinel passed
separately in `logs/ahci-nondata-focused.log` and `.exit`;
production source was unchanged during the full run. These are host-driven
integration tests, not Google's kernel binding the AHCI driver or identifying
the disk. Original Link L1/L2/L3 remain unachieved.

## SATA-specific discovery requirements

Follow-up source review on 2026-11-18 changes the next implementation step:
implement transfer-mode state together with its IDENTIFY projection, rather than
trying a PIO0-only response with IORDY cleared. SATA 3.0 section 13.2.1 overrides
several generic ATA reporting rules for a serial device:

| IDENTIFY word | SATA 3.0 reference | Required reporting |
| --- | --- | --- |
| 49 | 13.2.1.4 | IORDY support and ability to disable it, bits 11 and 10 |
| 53 | 13.2.1.6 | Validity bits 0–2 set |
| 63 | 13.2.1.8 | MWDMA modes 0–2 supported |
| 64 | 13.2.1.9 | PIO modes 3 and 4 supported |
| 65–68 | 13.2.1.10–13 | Timing fields report 120 ns |
| 88 | 13.2.1.21 | UDMA modes 0–5 supported |
| 93 | 13.2.1.23 | Zero |

These are specification requirements, not observed SanDisk values. They are not
yet emitted by CrOS-Box. Selected-mode fields must reflect device state rather
than being copied from the supported-mode mask. The underlying virtual disk and
transport must actually implement the advertised operation paths.

The pinned original `ata_dev_set_mode` calls `ata_dev_set_xfermode` and then
`ata_dev_revalidate`, except for an existing device-specific NOSETXFER quirk.
`ata_dev_set_xfermode` uses SET FEATURES feature `03h`, with the selected mode
or the IORDY-disable request in COUNT, through a polled non-data command.
CrOS-Box must not impersonate a quirked model to bypass this exchange.

ACS-3 section 7.45.8 supplies the mode encoding: default PIO `00h`, default
PIO with IORDY disabled `01h`, explicit PIO `08h + mode`, MWDMA `20h + mode`,
and UDMA `40h + mode`. Selecting UDMA disables an enabled MWDMA mode and vice
versa. Section 7.45.15 separately governs software-reset default restoration;
SATA 3.0 section 13.5 governs preservation across COMRESET. These are distinct
reset domains, not a single unconditional clearing of mode state.

Implementation acceptance before claiming this discovery dependency satisfied:

1. Validate requested modes against the explicit virtual disk contract; apply
   supported requests to real state and reject others without state mutation.
2. Generate IDENTIFY supported/enabled fields from that same state. Verify the
   original driver's post-SET FEATURES revalidation consumes consistent data.
3. Preserve or restore settings according to the selected SRST/COMRESET policy;
   keep power-on defaults separate and reject stale command completions.
4. Publish the non-data completion through the existing D2H path only after the
   setting transition. Test mode changes, invalid requests and reset sequences.
5. Establish the remaining command-set and IDENTIFY words before attaching the
   device. Passing a mode-state test alone will not establish Link disk discovery.

Rechecked local SHA-256 values: SATA PDF
`44f97a66a8aab2df66e7193bdc85b6c9dfe120fb693026d2d65ee0c3b9c64fb0`;
pinned `libata-core.c`
`3a4adacfad3dafc34061afaa3d7c9f717077b47c9a63745da08e1f7ae6487247`.

## Internal mode state implementation

`ata_device_set_features` now implements decoded feature 03h mode selection and
66h/CCh software-reset policy, gated by current generation and a ready, idle
device. Unsupported requests leave state unchanged. PIO selection and DMA family
selection remain distinct; a single DMA-family field prevents simultaneous
MWDMA/UDMA enablement. The last successful transfer request is retained.

Explicit virtual-disk choices: initial PIO0 with IORDY enabled, no DMA family
selected, and preservation on SRST. Enabling revert-to-defaults makes SRST restore
these transfer defaults; disabling it preserves changes across SRST. These are
model defaults and a permitted policy, not measured SanDisk values. Generation
exhaustion rejects reset before changing settings. COMRESET and complete power
lifecycle are still absent and must not reuse SRST indiscriminately.

This function changes internal device state only. It emits no IDENTIFY words or
completion FIS, does not establish PHY speed or electrical timing, and does not
make the remaining ATA command set operational. The future dispatcher must
validate the non-data command and publish completion after the transition;
IDENTIFY must project the same state. No guest-visible capability claim is added.

Review corrected the earlier section map from 13.2.2 (PACKET devices) to 13.2.1
(ATA devices), checked against the preserved SATA source. The corresponding mode
requirements are the same; the source citations now identify the correct device.

Validation: the full native Windows suite exited 0 on 2026-11-18, including the
expanded mode-state and reset tests (`logs/native-suite-ata-modes.log`). Review
found no blocking state-transition defect. No original Link guest was exercised.

## Transfer-mode controller integration (2026-11-19)

The non-data dispatcher now routes EFh with subcommand 03h through the existing
ATA transfer-state implementation. The pinned original kernel's
`ata_dev_set_xfermode` builds this non-data taskfile with a polling flag; source
intent alone does not establish successful guest execution. ACS-3 sections
7.45.4/7.45.8 and table 202 provide the command and normal-output contract.

The dispatcher accepts an eight-bit mode count, zero LBA fields and no PRDT.
It does not require the device LBA bit, which is N/A for SET FEATURES. The
device state is staged on a copy, with normal FIS and completion destinations
validated before publication. Successful publication commits the selected mode
and retires the command with zero PRDBC. Unused normal-output fields are zero.
Other subcommands, unsupported modes and unimplemented nIEN behavior stop
explicitly; this is not ATA ABRT/error-taskfile handling or complete SET FEATURES.

The PCI test selects UDMA5, changes to MWDMA2, then disables IORDY. It checks
real device state, other-port isolation, normal FIS and zero payload transfer.
Rejected mode/count/subcommand inputs and overlapping completion buffers retain
the full device/receiver state, RAM and cleared interrupt causes. The test
failed before routing existed and passed after implementation. Full-suite
artifacts: `logs/native-suite-ahci-set-mode.log` and `.exit`. Mode-state reset
tests remain in the suite. IDENTIFY projection/revalidation and original Link
driver integration are still unfinished; no guest boot gate is newly satisfied.

## Unsupported transfer-mode error response (2026-11-19)

The subsequent error-path integration replaces the explicit stop for a
well-formed EFh/03h request whose mode is unsupported. ACS-3 7.45.5 and table 219
require ABRT for an unsupported subcommand input. The virtual disk now sends
ERROR=04h and STATUS=41h through a real D2H response. The normal ready state is
retained, ERR is asserted, and unused outputs are zero. Other SET FEATURES
subcommands and unimplemented controller/input cases remain explicit stops.

The scheduler returns DEVICE_ERROR distinctly from COMPLETE and STOP. Existing
AHCI receive handling publishes the error FIS/TFD, raises TFES and marks the
receiver halted. CI, selected slot and guest PRDBC are retained; mode selection
is unchanged. The port owner synchronizes the interrupt source. An interrupt
acknowledgment clears the cause but does not recover the halted receiver.

The integration test submits unsupported UDMA6 through PCI/HBA, checks the
exact error FIS, TFD, new TFES, retained command/PRDBC and unchanged ATA state,
then verifies subsequent work cannot run and IRQ acknowledgment is not recovery.
The assertion failed on the prior explicit-stop implementation and passed with
the error path. Validation artifacts: `logs/native-suite-ahci-abort.log` and
`.exit`. This is only the defined mode-rejection case; general ATA error mapping
and the controller stop/reset/restart recovery sequence remain unfinished.

## Non-busy taskfile-error restart (2026-11-19)

The port now implements the stop/restart portion of AHCI 1.3.1 sections
5.3.2.10, 5.3.16.6 and 6.2.2.1 for a fully published non-busy taskfile error.
Clearing ST discards CI and the selected slot, resets CCS, invalidates the old
receiver epoch and leaves the fatal-error wait state. Device settings, TFD,
interrupt causes, received FIS and guest PRDBC remain intact. Restart permits a
new command; its actual response replaces the prior error taskfile.

The normative ERR:WaitForClear definition allows CR to remain set until ST is
cleared. CrOS-Box retains that option rather than changing the engine invariant
based only on section 6.2.2's earlier prose. Writing ST=1 again, or acknowledging
TFES, does not recover the port. Busy/DRQ, pending receive, PIO and ordinary
active-command cases remain explicit unsupported drains.

The pinned Link `ahci_error_handler` calls stop/start for a non-frozen port;
`ahci_stop_engine` clears ST and polls CR. The host-driven PCI test follows that
register sequence after a real unsupported-mode ABRT, then completes a valid
mode command. It also checks rejected busy/incomplete work and retention of an
unacknowledged TFES across stop. The first test failed at the ST-clear write
before this implementation. Full-suite artifacts are
`logs/native-suite-ahci-error-restart.log` and `.exit`. This does not implement
COMRESET, NCQ, SError reporting, asynchronous draining, or the entire original
kernel error handler. No original Link storage discovery gate is established.

## WRITE DMA EXT and flush controller integration (2026-11-19)

The scheduler now dispatches WRITE DMA EXT (35h) through a dedicated write entry
point sharing the read path's metadata/PRDT validation. Header W must be set.
The backend consumes guest payload, writes it and flushes before publishing
normal completion (ACS-3 7.59.4/table 211). READ DMA EXT remains a separate,
strict read entry point. The existing dispatch status enum retains its legacy
DMA_READ prefix for both directions.

FLUSH CACHE (E7h) and FLUSH CACHE EXT (EAh) use the non-data dispatcher and real
backend flush. Their output follows ACS-3 7.10/7.11 and tables 202/211. There is
no volatile device-cache model; host flush errors remain explicit stops instead
of successful completion. E7h's unused taskfile inputs are ignored; EAh reserved
inputs must be zero in this subset. Neither requires the N/A device LBA bit.

A PCI-driven test writes a distinct pattern to a temporary backing file and
checks actual bytes, PRDBC, CI and DHRS/descriptor causes. Read-only backing,
wrong transfer direction and a payload aliasing command headers reject before
writes. Each flush form is tested with an unavailable descriptor, which leaves
RAM and receiver state unchanged, followed by successful backend flush and
zero-byte completion. The test failed on missing write dispatch before the
implementation. Full-suite artifacts: `logs/native-suite-ahci-write-flush.log`
and `.exit`.

A write/flush failure may occur after partial persistent changes; there is no
rollback promise or physical power-loss guarantee. General ATA error mapping,
IDENTIFY, additional advertised command-set requirements and original Link
storage discovery remain unfinished. Only disposable test files were written.

## READ SECTORS EXT PIO integration (2026-11-19)

The controller now dispatches 24h through PIO input, preserving the distinction
from READ DMA EXT. A separate device payload API enforces readiness, reset
sequence token, 48-bit range and decoded count before reading host-owned
storage. The controller validates all command/PRDT/completion ranges, allocates
the complete payload (at most 32 MiB), and reads it before publishing any PIO
setup or data. A backend short read leaves guest memory and receiver unchanged.

Each logical sector is a 512-byte DRQ block. The setup uses DRQ=1/BSY=0 and
I=1; intermediate E_Status has BSY=1, and the final E_Status has BSY/DRQ=0,
following SATA 3.0 section 11.7 and ACS-3 READ SECTORS EXT. DRDY remains set.
The existing PIO receiver advances through the PRDT, publishes PSFIS at +20h,
updates PRDBC, retires CI on final E_Status, and raises PSS/completed-descriptor
causes. It does not invent a final D2H register FIS at +40h. The serialized
scheduler synchronizes the final interrupt state before returning to the guest.

The PCI integration test reads two distinct sectors, checks final PSFIS,
1,024-byte completion and PSS/IOC, and proves an initially missing second
sector produces no guest publication. Device tests cover stale/unready access,
range overflow and wrong buffer size. The integration assertion failed before
24h dispatch and passed afterward. Full-suite artifacts:
`logs/native-suite-ahci-pio-read-final.log` and `.exit`.

Review found that rescanning the complete PRDT for every sector would make a
valid maximum-size request take billions of descriptor iterations. A
command-scoped PIO stream now validates the immutable descriptor snapshot once
and advances a cursor for copying and IOC boundaries. The regression transfers
32 MiB in 65,536 blocks through 65,535 descriptors, including one descriptor
spanning two blocks. It also checks malformed late descriptors, stale epochs
and incorrect block lengths. The initial `native-suite-ahci-pio-read` run
predates this correction; only the final run covers the cursor implementation.

This is a synchronous prefetch implementation, not asynchronous media timing,
link CRC/retry, ATA read-error FIS mapping, or PIO output. It provides a tested
PIO command path for subsequent IDENTIFY work; no identification payload or
new compliance capability is advertised, and original Link disk discovery is
still unachieved.

## WRITE SECTORS EXT PIO integration (2026-11-19)

34h now uses the PIO output protocol rather than the DMA-write shortcut. The
setup receiver records direction, and separate input/output stream APIs reject
mismatched use. Output setup requires busy ending status; the linear cursor
gathers guest data into host-owned device storage without modifying the source.
SATA 3.0 section 11.8 requires I=0 on the first setup, I=1 on subsequent setups,
and BSY=1/DRQ=0 in every ending status. AHCI 5.3.9/5.3.10 update progress and
PIO/descriptor causes. These block transfers do not retire the command.

After all blocks arrive, the device validates the decoded range and performs
actual backing writes and flush. Only success produces the final D2H status,
PRDBC update and CI retirement. No volatile device cache is advertised.
If the backend fails after the PIO transfer, BACKEND_PROGRESS_ERROR returns an
explicit emulator stop while retaining the observed byte count, busy state,
selected slot, CI and PIO/descriptor causes. It does not publish a successful
status or discard progress merely because final completion failed. This case
still requires general ATA error mapping/recovery work. Partial media writes
remain possible; no rollback or physical power-loss guarantee is implied.

Transport tests distinguish first/subsequent setup interrupts, transfer
across PRD boundaries, wrong-direction calls and separate final D2H retirement.
The PCI test writes two distinct sectors through 34h, checks the real backing
bytes and final PSFIS/RFIS/PRDBC/causes, then tests an unavailable backend after
payload transfer. Device tests cover stale generation, range and read-only
rejection. The output API and controller assertions failed before implementation
and passed afterward. Full-suite artifacts: `logs/native-suite-ahci-pio-write.log`
and `.exit`. IDENTIFY and original Link disk discovery remain unfinished.
