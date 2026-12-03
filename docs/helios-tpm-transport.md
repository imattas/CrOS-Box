# Helios TPM transport investigation

The original Hatch root/init diagnostic reaches `TPM not available`. The current
Gumboz ACPI model exposes Cr50 through DesignWare I2C and AMD GPIO; the original
Hatch recovery kernel enumerates that I2C child but leaves its probe deferred.
Adding an Intel name to the AMD GPIO device would not implement Helios.

## Source evidence

[The source manifest](helios-tpm-source-evidence.json) records URLs and SHA-256
hashes. The public `firmware-hatch-12672.B` branch was resolved to immutable
coreboot commit `f9e2befdbe719d212ef5d174ea2bcdcd01370dad`. This is relevant branch
evidence, **not proof that it reproduces the extracted 12672.28.0 AP binary**.
The kernel sources are pinned to the original kernel revision `a4b7ca125cbd`.

The baseboard device tree places `google,cr50` on GSPI0 at PCI 00:1e.2,
chip select 0, exposed through `ACPI_DT_NAMESPACE_HID`. Its interrupt resource
is `ACPI_IRQ_EDGE_LOW(GPP_C21_IRQ)`, with GPP_C21_IRQ defined as 0x5d.
Helios configures GSPI0 for early initialization at 1 MHz and PCI mode.
Kconfig's TPM interrupt value 53 refers to GPE0_DW1_21; it must not be substituted
for IRQ 0x5d. The public source also disables GPIO community dynamic clock gating
because short pulses, particularly Cr50 IRQ pulses, could otherwise be missed.

The original installed kernel enables LPSS, its PCI frontend, PXA2xx SPI and
Cr50 SPI. The LPSS PCI source supports several controller IDs; their presence
does not establish which ID or reset state belongs to this particular Helios.

## Transport contract established by the original driver

- Each transfer uses a four-byte header: read bit 7 plus length minus one,
  byte 0xd4, then the high and low address bytes. Payload chunks are at most
  64 bytes, and chip select spans header, readiness polling and payload.
- Cr50 readiness is checked in a separate one-byte transfer after the header.
  The Cr50-specific driver deliberately does not accept readiness during the
  header. Readiness must correspond to actual device state.
- After inactivity the driver asserts chip select without payload for 1 ms,
  then waits for wake-up. Empty transfers therefore cannot simply be rejected
  as malformed commands by a future controller/transport integration.
- The ready IRQ completes an inter-transaction wait. It is not a TPM-command
  success response. The driver confirms observed IRQs before relying on them
  and otherwise falls back to its own documented delays.
- The driver requests `IRQF_TRIGGER_RISING`, while the public board resource
  describes edge-low. The ACPI/IRQ polarity path needs explicit investigation;
  neither description alone justifies choosing an arbitrary virtual edge.
- Probe accesses a streaming firmware-version register at 0x0f90: a write
  resets the string cursor, followed by four-byte reads. The existing I2C
  register-selector model does not supply this SPI contract.

## Implementation dependencies and next work

Keep the TPM command backend, Cr50 SPI device, Intel GSPI controller, and
interrupt routing separate. Reuse the existing persistent command engine only
where its behavior matches the SPI-facing TIS register contract. Do not translate
all SPI register offsets mechanically into the four I2C selectors.

Next, inspect original TIS core accesses and the matching Cr50 firmware's SPI
implementation, then implement a bounded SPI transport against those sources.
Tests must cover header decoding, actual FIFO effects, readiness, partial and
aborted transfers, wake behavior, and unsupported addresses. Integrating it
requires a documented LPSS controller identity and register model plus ACPI and
interrupt routing. This is implementation work remaining, not proof of an
evidence-blocked project.

No runtime device was changed or guest probe rerun for this source investigation.
Source downloads and hashes were checked; no full Windows regression run was
performed. No new TPM initialization, i915 device, DRM node or graphical login
is claimed. Existing Gumboz I2C behavior and unsupported hardware stops remain
unchanged.

## Awake SPI framing component

`cr50_spi.c` now implements a separate, bounded, byte-clocked transport, using
the public Cr50 `chip/g/spp_tpm.c` at commit
`4ee55542857246a4d6d7898e86deafe978369510` as the device-side reference. Its hash
is included in the source manifest. That reference is not a claim of matching
the installed Helios GSC firmware version.

The state machine accepts a four-byte header, a separate readiness byte, and
1–64 payload bytes. It decodes the 24-bit address and limits support to locality
zero without aliasing other localities. As in the firmware, header bit 6 is
ignored. Read callbacks fetch a snapshot at header completion, before payload
clocking; aborting afterward does not undo the endpoint read. Write callbacks
run only after the complete payload and chip-select release. Readiness reflects
a prepared snapshot or available write buffer, not TPM command completion.

Register callbacks own actual register/FIFO semantics and must reject failures
without partial changes. The framing component supplies no identity, status,
firmware version or TPM response. Unsupported endpoint accesses, partial headers,
partial payloads, overlong transactions and callback failures return explicit
host errors. These error returns describe the emulator's supported scope, not
invented electrical error packets or claims about malformed physical traffic.
Unused response bits use zero; only the defined readiness bit is meaningful
outside a read payload.

This component models an already-awake endpoint. Empty chip-select cycles are
accepted but do not implement sleep/wake timing. Resetting framing discards the
current transaction without resetting persistent endpoint state. IRQ generation,
delayed readiness, the full SPI TIS register adapter, Intel GSPI registers and
guest attachment remain unimplemented. In particular the current I2C register
layer is not silently reused as a complete SPI register backend.

`test_cr50_spi.c` initially failed to link because the API had no implementation.
The implemented tests exercise every supported payload length, deferred write
effects, read snapshots, aborts, framing reset, locality/address rejection,
unsupported callbacks and explicit failure recovery. A stateful byte-array
endpoint verifies transport effects; it is not a TPM engine or guest test.
The test is part of `scripts/build-windows.ps1` and thus the native regression suite.

The pinned `tpm_tis_core.c` also reads and writes TPM_INT_ENABLE during probe,
reads status with both one-byte and four-byte operations, and uses a one-byte
status write for command-ready/GO. These are additional adapter requirements:
the current `cr50_read/write` I2C API accepts four-byte status accesses only.
The public Cr50 register source does not establish a normal INT_ENABLE case in
its get/put switch. Do not manufacture a zero-valued register to bridge this
gap; investigate the actual firmware/driver interaction before guest attachment.

Validation: the complete native Windows suite finished with process exit 0 and
`logs/native-suite-cr50-spi.exit` equal to 0. Its log ends with the full native
compatibility success message. Both preserved original installations reached
`localhost login:` in fresh `cros-box-installed-tpm.log` and
`fresh-20261117-regression-boot.log` outputs. Existing STRAP0 and ASF01 explicit-stop
regressions passed. These guest runs protect the Gumboz baseline; they do not
exercise the new SPI transport or establish Hatch TPM/graphics integration.

## Bundled production payload cross-check

[Original payload evidence](hatch-cr50-register-evidence.json) inventories both
Cr50 update files in the original Hatch ROOT-A. Production is 524288 bytes,
SHA-256 `5eba08822d3afcfa8920a61ec4d5d06dddcc1f1637e8781ed96d8755f358d5ec`,
and embeds `cr50_v6.60_mp.92-e8f3bcfb2f`. Prepvt is a separate payload with
`cr50_v6.55_pp.90-13c11f718d`. These packaged updates do not establish what
firmware a physical Helios currently runs. Neither was flashed or executed.

Looking up production revision `e8f3bcfb2f` in the public EC and Cr50 repository
locations returned HTTP 404. This is a limited lookup result, not proof that
matching source is unavailable everywhere. The existing public Cr50 branch tip
is dated November 2026; it must not be described as simply older than the
production binary. Source-to-binary equivalence remains unestablished.

Static Thumb decoding of the hash-pinned production payload identifies a
candidate `tpm_register_get` at mapped address 0x6dd90 through its diagnostic
string literal and register dispatch. The evidence records exact file offsets,
range hashes and decoded instructions. Offset 0x08 takes the default diagnostic
branch and returns without an explicit destination-buffer write in that path.
The routine preserves the destination pointer in r6; the default path never
uses it as a store destination. The logging callee and SPI transmit-buffer
lifecycle have not been traced, so this is **not proof of a wire readback value**.

This agrees with the public register switch's absence of an INT_ENABLE case,
but does not justify inventing a zero or persistent register value. The next
specific investigation is to identify the SPI caller in this same production
payload and establish how it prepares, reuses and publishes its transmit buffer.
That can determine whether the observed compatibility depends on retained
buffer data. Keep the SPI endpoint unsupported at this register until then.

This follow-up changes no device model. Payload hashes, literal-reference
arithmetic and full decoding of the recorded instruction ranges were checked;
no new guest run or full Windows suite was performed.

### Controlled execution of the original SPI caller

`tools/trace_hatch_cr50_spi.py` executes the hash-pinned production payload's
original receive handler, register-read routine and cycle-reset routine under
Unicorn 2.1.4. It maps the first firmware copy at 0x40000, RAM and a bounded SPP
fixture. It intercepts only diagnostic logging and sleep-accounting callees;
the register dispatch, snapshot buffer and FIFO-copy instructions execute from
the original bytes. The script refuses an unexpected payload hash and bounds
each call to 100000 instructions. It does not patch firmware or run in WHP.

The inferred receive handler at 0x61920 calls the register reader at 0x6dd90,
with destination 0x18ff6, then publishes a ready byte and payload into the SPP
TX FIFO. Original cycle reset at 0x618f0 resets framing but preserves that buffer.
The controlled observations are:

| Sequence | Published bytes (ready marker followed by payload) |
| --- | --- |
| Read INT_ENABLE after seeded buffer | `01 a1 b2 c3 d4` |
| Read DID/VID | `01 e0 1a 28 00` |
| Read INT_ENABLE again | `01 e0 1a 28 00` |
| Read one byte of ACCESS | `01 80` |
| Read INT_ENABLE again | `01 80 1a 28 00` |

The read cursor, initial RAM, peripheral space and initial buffer are explicitly
controlled fixtures. The original code advances the TX write cursor by exactly
the number of published bytes. Assertions check FIFO contents and buffer
preservation on CS release. This supports retained-byte semantics for the
specific tested INT_ENABLE reads; it does not justify fabricating a constant
zero register or accepting every unknown operation.

The [execution record](hatch-cr50-spi-execution.json) includes hook identities,
payload hash, fixture state and all samples. Reproduce with
`.venv-tools/Scripts/python.exe tools/trace_hatch_cr50_spi.py` after installing
the analysis-only dependency `unicorn==2.1.4` and extracting the original payload
as `downloads/hatch-cr50.bin.prod`. No firmware binaries are committed.

This is original-instruction evidence with controlled peripheral values, not a
physical wire trace, complete GSC execution or original ChromeOS integration.
The next backend change must explicitly preserve SPI buffer lifetime, establish
INT_ENABLE write behavior, and distinguish the ready pulse from TPM command
completion. No native device behavior changed in this investigation, so the
full Windows suite was not rerun; its last complete pass remains
`logs/native-suite-cr50-spi.log`.

### INT_ENABLE write-path evidence

The same harness now sends four-byte writes of `00000000`, `0f000000` and
`ffffffff` through the original SPI receive handler, with an explicit poll byte
and chip-select release. It reaches the original register-write routine at
0x6f22c and its default logging tail at 0x6f2a2. An instruction-memory hook
asserts that every store in that routine's executed path targets the test stack:
11 stack stores and zero non-stack stores per invocation. Logging and sleep
accounting remain intercepted as documented above.

For each write, the harness also compares RAM 0x10000–0x17fff and all 65 bytes
of the seeded SPI transmit buffer before and after the transaction. Both remain
unchanged. A following INT_ENABLE read still publishes `01 80 1a 28 00`, the
retained snapshot from the preceding ACCESS/DID_VID reads. The execution JSON
now records eight reads and three writes.

This establishes a specific register operation that completes without storing
interrupt-enable state in this controlled production-firmware path. It is not
a generic permission to accept unknown registers. The next implementation can
support four-byte offset-0x08 writes explicitly and preserve the SPI read
snapshot independently of write payload buffering. The broader TIS register
adapter, firmware-version identity, controller and IRQ integration remain work.

Two complete harness runs reproduced the updated record. No VMM device code
changed, no new ChromeOS boot was run, and the native suite was not repeated.

## Bounded SPI register backend

`cr50_spi_regs.c` connects the framing callbacks to the existing Cr50 command
state machine, without changing the Gumboz I2C transport. It implements:

- ACCESS at 0x00, one byte; DID/VID at 0xf00, four bytes, through the existing
  register backend.
- STS at 0x18, one or four bytes. Single-byte writes are zero-extended for the
  existing status API; single-byte reads replace only one snapshot byte, as
  the original firmware's `copy_bytes` does.
- FIFO at 0x24, currently bounded to the existing backend's 62-byte write and
  63-byte read limits. Payload, locality and command/response state transitions
  are real; no response is synthesized by the adapter.
- Four-byte reads of 0x08 publish the retained read snapshot. Four-byte writes
  are explicit no-state-change operations supported by the production trace.
  No other unknown register or width inherits this treatment.

The read snapshot is separate from the framing layer's write buffer. Successful
short reads replace only their prefix. Framing reset preserves it. Adapter
initialization marks its bytes unknown and does not reset the attached TPM;
reading 0x08 before four snapshot bytes are established fails rather than
inventing initial zero values. Platform cold-reset snapshot initialization is
not yet modeled. Failed endpoint accesses preserve output and snapshot data.

Writes stage the existing register object before committing. This avoids
partial command-buffer changes from rejected FIFO input. An actual command
engine failure instead commits the explicit fault state, preventing a retry
from disguising a failed command as success.

The focused test first failed for the missing adapter implementation. It now
replays the traced DID/VID → INT_ENABLE → ACCESS → INT_ENABLE sequence through
SPI framing, verifies write preservation and framing reset, and sends a complete
test command through locality acquisition, command-ready, FIFO, GO and response
FIFO reads. Its explicit fixture engine returns TPM_RC_COMMAND_CODE; this is
not a real TPM-engine integration claim. Tests cover unsupported addresses and
widths, invalid FIFO input without partial mutation, absent engines, engine
faults, missing device/context, null buffers and unknown initial snapshot bytes.

This is component integration only. The original kernel's complete SPI probe
still requires capability/revision/version handling and register access before
locality acquisition, among other details. The existing 62-byte FIFO-write limit
is an I2C-derived backend restriction and must be addressed for SPI's advertised
burst size before guest attachment. Intel GSPI, IRQ routing and wake behavior
remain separate work. No new Hatch TPM discovery or i915 initialization follows
from these tests.

Validation completed in `logs/native-suite-cr50-spi-regs.log`: full native
Windows success message, process exit 0 and matching `.exit` value 0. Both
preserved installations reached `localhost login:` in fresh logs. The suite
included the new adapter test, existing TPM tests, and STRAP0/ASF01 stop checks.
These original-guest results preserve the Gumboz baseline; they do not exercise
the new SPI backend or demonstrate Hatch TPM availability.

## SPI widths and probe-register follow-up

The original-instruction harness now also verifies capability 0x14 returning
`15 06 00 30`, revision 0xf04 returning `00`, and four-byte STS returning
`80 3f 00 04` before locality acquisition, with the latter status explicitly
seeded in its RAM fixture. These reads execute the original dispatch and SPI
FIFO-publication instructions. Independent ready-state fixtures then receive
62-, 63- and 64-byte writes through the original SPI handler. All three produce
the exact command bytes, the expected write index, receiving state and EXPECT
bit for an incomplete 2048-byte command. The record contains eleven reads,
three INT_ENABLE writes and three FIFO writes; a second run reproduced it.

The common register backend now accepts FIFO writes up to 64 bytes. The I2C
transport retains its independent selector-plus-payload frame limit; this does
not enlarge its 62-byte payload. The SPI adapter supports four-byte capability
and one-byte revision reads with the observed values. Common status reads no
longer require locality ownership, matching the original register-read path.
Writes and FIFO consumption retain their existing ownership checks.

The extended adapter regression initially failed at the missing probe register
access. It now verifies the new reads, a full 2048-byte command assembled with
63/1/64-byte SPI writes, exact capacity and rejected overflow without mutation,
EXPECT clearing when the complete command is received, and the I2C bus rejecting
a 63rd payload byte. Existing common Cr50 tests also pass. This supersedes the
62-byte SPI-write restriction and pre-locality status limitation described in
the earlier checkpoint above. SPI FIFO reads remain limited to the advertised
63-byte burst, and firmware-version handling remains unsupported.

No guest has exercised this SPI adapter yet. The next integration gates are a
real TPM-engine transaction through SPI, explicit firmware-version/reset policy,
and the Intel GSPI/ACPI/IRQ path. Those are required before claiming the original
Hatch driver initializes its TPM. Graphics and the complete boot chain remain
independent incomplete milestones.

Validation completed: `logs/native-suite-cr50-spi-widths.log` ends with the full
native Windows success message, with process exit 0 and `.exit` value 0. Both
preserved original installations reached `localhost login:` in fresh logs.
STRAP0/ASF01 explicit stops and the shared TPM regressions remain passing.
These runs do not constitute original-guest use of the new SPI backend.

## Real software TPM engine through SPI

`test_tpm_engine.c` now supports `--spi`, routing locality acquisition, status
controls, command FIFO writes, status polling and response FIFO reads through
the byte-clocked SPI transport and register adapter. SPI command chunks use
the advertised 63-byte burst; controls use one-byte status writes. The existing
direct-register mode remains a separate control. `scripts/test-tpm-engine.ps1` runs
create/clear/verify as three separate processes for each mode, with unique
state directories so neither mode can satisfy the other's persistence checks.

The unauthorized owner-auth operation now traverses the selected transport too;
its real TPM_RC_BAD_AUTH response is checked explicitly. This replaces the
previous direct-engine bypass for that particular test. Firmware-style
`tpm_boot_os_handoff` still invokes the engine directly by design; subsequent
platform/owner-state queries use the selected transport. The intentional failed
handoff fixture prints a failure diagnostic and is asserted to fail; it is not
a regression or an emulated successful TPM response.

The focused run passed in both modes, including actual Startup/Shutdown,
CreatePrimary/ContextSave/ContextLoad, owner-auth persistence over engine reset
and process exit, rejected unauthorized change, Clear, and cleared-state
persistence on reopen. SPI mode recorded 206 transactions for create, 65 for
clear, and 111 for verify. Create exercised 63-byte FIFO writes. No fixture
response replaces the TPM engine on these SPI command paths.

This is native host component integration with the existing persistent software
TPM engine. It does not execute Google's SPI driver, emulate Intel GSPI, or
establish physical Cr50 security. The remaining guest prerequisites include
firmware-version/reset semantics and Intel controller/ACPI/interrupt integration.

The full native Windows suite also passed: process exit 0,
`logs/native-suite-tpm-spi-engine.exit` value 0, and the final success message in
the matching `.log`. Both original preserved ChromeOS installations reached
`localhost login:` in fresh logs. The new SPI create/clear/verify checks ran
inside that suite, along with STRAP0/ASF01 stop checks and existing TPM tests.

## Explicitly provisioned firmware-version stream

The register adapter now supports the mechanics of 0xf90 without inventing its
identity string. The platform must call `cr50_spi_regs_set_version` once per
adapter initialization with a nonempty, NUL-terminated value of at most 80 bytes,
including the terminator. No production board currently supplies that value.
Absent configuration still produces an explicit unsupported read/write result.

Successful reads of 1–64 bytes advance the cursor until the terminator, then
return zeros without advancing farther. A one-byte write of any value resets
the cursor without replacing the read snapshot. Reads fetch data when the SPI
header completes, so aborting the later payload phase does not roll the cursor
back. Framing reset leaves version configuration and cursor intact; adapter
initialization discards both, without resetting the separate TPM engine. This
is an explicit object lifecycle, not a claim about every physical GSC reset.

The production-instruction harness uses a clearly synthetic `fixture-version`
RAM string to verify these mechanics. It observes `fixt`, `ure-`, resets with
0xa5, observes `fixt` again, and then reaches persistent zero padding with
cursor 15. It neither runs the production version-string constructor nor
establishes the real Helios chip revision, board version or active RO/RW slots.
The public `set_version_string` implementation requires all those inputs.

The new API test initially failed to link before implementation. Passing tests
cover the original-instruction sequence through SPI, snapshot preservation on
writes, aborted reads, configuration rejection without mutation, duplicate
configuration, unterminated/oversized strings, a 79-character string plus NUL,
64-byte reads, zero padding, unsupported widths and reinitialization. The
64-byte snapshot mask is handled explicitly to avoid a shift by 64. The original
instruction trace reproduced on a second run and is recorded in the execution
JSON; its test string is explicitly marked as not an actual identity.

This removes the stream-mechanics implementation gap. It does not remove the
board-identity evidence requirement or the Intel GSPI/ACPI/IRQ integration work,
and it does not establish original ChromeOS TPM discovery or graphics.

The subsequent [GSPI controller contract audit](helios-gspi-contract.md)
identifies the original LPSS/MFD probe path and a missing capability-field
definition: the driver consumes chip-select bits that Intel's public GSPI
table labels reserved without a numeric default. Zero-filling them would
cause controller registration to fail. The audit records the distinct GSPI,
UART and I2C documentation URLs and the clock-gated CS behavior required
before attaching this endpoint.

Validation: full native Windows suite passed in
`logs/native-suite-cr50-version.log`, process exit 0 and `.exit` value 0. Both
preserved installations reached `localhost login:` in fresh logs. The suite
also ran the persistent SPI TPM lifecycle checks and STRAP0/ASF01 explicit-stop
regressions. No original guest used a configured firmware-version stream.

## IDMA integration prerequisite

The [IDMA register model](intel-idma-register-model.md) now connects channel
programming, memory-backed descriptor chains, actual memory/peripheral byte
movement and completion events into an interrupt bank. This is a host component
path with synthetic endpoints, not yet an original ChromeOS SPI-driver path.
SSP FIFO/handshake integration, LPSS identity and capability fields, ACPI/PCI
routing and the remaining DMA lifecycle modes are still required before the
Cr50 endpoint can be reached through the original Helios controller interface.
