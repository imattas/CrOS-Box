# Register-driven IDMA transfers and completion events

`intel_idma` connects the existing descriptor executor, block data path and
interrupt bank behind a two-channel register interface. The model executes
actual memory/peripheral callbacks after channel-enable writes. It is not yet
mapped into the guest's PCI address space or connected to an Intel SSP device.

## Supported programming path

Offsets are relative to the IDMA child, whose LPSS BAR0 offset is 0x800.
The per-channel stride is 0x58. Implemented 32-bit registers include SAR/DAR/LLP
low/high words, CTL_LO/HI and CFG_LO/HI; the shared registers include DMA config
0x398, channel enable 0x3a0, and the existing interrupt-bank offsets. Other
widths/registers return unsupported.

The supported path follows the pinned driver control sequence: configure the
channel, enable global DMA, program both LLP enable bits and a descriptor
pointer, then enable the channel using its write-enable bit. No memory is read
by the enable write itself. Explicit subsequent steps fetch and execute the
descriptor chain. The register model supports the block executor's single-beat,
1/2/4-byte memory/peripheral modes, with no status writeback or partial chaining.
CFG_HI=1 is the currently supported execution configuration, corresponding to
the pinned driver's source-interface 1/destination-interface 0 assignment. The
backend provides the abstract peripheral; physical SSP routing remains separate.

Both channels can be enabled in one write. All requested transitions are
validated before either channel is changed; an invalid second channel cannot
partially start the first. Writes without channel write-enable bits preserve
state. A channel-enable write while global DMA is disabled has the documented
no-op behavior. Enabling an already enabled channel does not restart its list.

The CTL and address registers load from a descriptor only after its full control
prefix is fetched and validated. CTL_HI reports source-read progress while
enabled, and its programmed count while disabled. The initial 0x1ffff sentinel
does not trigger data movement before descriptor fetch. Live configuration/address
rewrites are rejected except for the bounded CFG_LO controls described below.

## Real completion and interrupt qualification

A channel's enable bit clears only when the executor delivers the final block's
last byte. With the current descriptor's INT_EN set, successful single-beat
source and destination callbacks record the corresponding transaction events;
block completion records a block event, and final-chain completion records a
transfer event. An uncompleted write or WAIT cannot generate completion.
INT_EN clear suppresses event generation without suppressing data movement.

Events flow through the existing raw/masked/pending/acknowledgement state machine.
For example, completing while masked retains RAW(XFER); unmasking then asserts
the combined interrupt callback, and acknowledging clears that pending bit.
This is actual component event delivery from real byte movement. The callback
is not yet a routed PCI/WHP interrupt or original-driver integration.

Backend faults and unsupported descriptors remain explicit executor failures;
they do not fabricate successful completion or a guessed hardware error response.
The enable bit remains set on those failures, and the caller must propagate the
stop rather than letting the original guest continue against invented status.

## Address readback and lifecycle boundaries

Intel's matching GSPI SAR/DAR definitions specify last bus-read/write address
readback, DWORD-aligned while active, and original programmed address when
disabled. The model tracks those addresses separately from its next-byte and
delivery counters. Before a corresponding data access has occurred, active
SAR/DAR reads are unsupported. Inactive SAR/DAR retain the programmed or
descriptor-loaded addresses. The SAR page was obtained from another official
Intel URL after the first URL timed out; its semantics are independently
recorded rather than inferred from the DAR page.

FIFO_EMPTY is derived from actual buffered data, not written by software. The
driver's CFG_LO read/modify/write may carry bit 9 back; the model ignores that
read-only bit while applying supported writable controls. SUSPEND pauses
execution without consuming descriptors, source data, or buffered bytes;
clearing SUSPEND resumes. DRAIN with a nonempty FIFO remains unsupported rather
than dropping staged bytes or claiming a partial destination word drained
successfully.

Global disable is asynchronous when channels are active. Intel 615146 rev 1.2
specifies that `DmaCfgReg.DMA_EN` continues to read as one until all channel
activity has terminated. The model records a pending request, rejects new
channel starts and re-enable while pending, and continues to expose enabled
state until each active chain either completes its real final destination
transfer or is stopped through the supported empty-FIFO path. It then clears
the effective enable state. A fault leaves the channel active and the global
disable pending; no completion is fabricated.

The pinned driver's stop path sets `CH_SUSP`, polls the read-only `FIFO_EMPTY`
bit, and then clears `CH_EN`. The model accepts that channel stop only while
suspended and with no buffered bytes. It stops the executor and clears
`CH_EN`, without emitting transfer/block completion; already latched interrupt
events remain intact. `CH_SUSP` pauses while retaining buffered bytes. DRAIN
with a nonempty FIFO, and `CH_EN` clear while unsuspended or nonempty, remain
explicit atomic stops because this implementation does not model their effect
on partially delivered data. The source driver's 100-poll timeout does not
turn a nonempty FIFO into an empty one or justify a successful completion.

Object reset clears channel/control/interrupt state and deasserts the combined
callback while retaining backend bindings. It does not undo previous external
writes. This is an internal reset API; platform PCI/LPSS reset and power-domain
wiring are not established by it. Channel scheduling is caller-driven and does
not claim physical arbitration or cycle timing.

## Validation and next dependency

`test_intel_idma.c` exercises both channels through register writes, real data
movement, masked completion, unmask/ack, descriptor INT_EN gating, read/delivery
separation, stalls, original control-sequence values, FIFO_EMPTY read/modify/write,
atomic multi-channel enable failure, deferred global disable across both
channels, rejection of re-enable while disable is pending, empty-FIFO channel
stop without a completion event, buffered suspend/resume preservation, invalid
drain/disable and multi-channel atomicity, descriptor faults without completion
or false global shutdown, reset deassertion,
and active versus disabled SAR/DAR readback, including unaligned byte addresses
whose active readback must remain DWORD-aligned.
The focused test passed after implementation. It is part of the native build.

The next integration dependency is the SSP FIFO/peripheral handshake model and
LPSS PCI/ACPI/interrupt routing, together with the unresolved GSPI capability
field. Unsuspended or nonempty channel cancellation, nonempty DRAIN, and
additional DMA modes remain explicit model limitations. No original Google driver has used this
register model, and i915/graphical login remain unachieved.

Existing source evidence is linked by the control, chain and interrupt documents.
The additional destination-register definition and hash are recorded in
`intel-idma-register-evidence.json`.

Validation completed on the final code, including SAR readback and the guard
against changing alignment controls while active: process exit 0,
`logs/native-suite-intel-idma-registers-final.exit` value 0, and the full-suite
success message in the corresponding `.log`. All four IDMA component tests ran.
Fresh `cros-box-installed-tpm.log` and
`fresh-20261117-regression-boot.log` both contain `localhost login:`. Existing
STRAP0/ASF01 stops, persistent TPM, firmware and original-kernel regressions
passed. An earlier suite run preceded the final SAR/alignment changes and is
not the validation basis for this implementation. No original guest accessed
the new IDMA register model in these runs.

Focused validation after the deferred-disable update: Windows Clang builds and
execution of `tests/test_intel_idma.c`, `tests/test_intel_idma_chain.c`,
`tests/test_intel_idma_block.c`, and `tests/test_intel_idma_irq.c` all passed.
The required full native Windows suite was then run from the repository root
with `scripts/test-windows.ps1` and exited 0. It retained the original-kernel,
NVRAM, source/target isolation, flash, and installed dm-verity checks. This
validates the included regressions, not original LPSS guest integration or
graphical login.
