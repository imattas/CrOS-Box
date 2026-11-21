# IDMA descriptor fetching and chained byte movement

`intel_idma_chain` connects the existing block data path to memory-backed
descriptors. It is an internal execution primitive, not a PCI device or full
IDMA controller. No original guest has exercised it yet.

## Evidence and supported mode

The descriptor layout comes from the pinned original `idma64_lli` declaration
and constructor probe in `intel-idma-transfer-evidence.json`. The LLP/CTL rules
come from the matching Intel GSPI definitions linked by that manifest. Source
and destination addresses, next LLP and CTL words occupy the first 32 bytes of
the 40-byte LLI. This implementation supports the no-status/no-writeback path:
SSTAT/DSTAT are not consumed or modified. The future controller must validate
the corresponding channel configuration before using this primitive.

The documented 32-bit LLI access width is used for eight little-endian reads
of the control prefix. Sequential reading is the model's scheduling choice;
no physical fetch-order or cycle-timing equivalence is claimed. The descriptors
must reside in mapped RAM, not a side-effecting device aperture. The read backend
is responsible for enforcing that restriction and its memory permissions.

Full 64-bit addresses are retained. Before any fetch, the pointer is checked for
four-byte alignment, control-prefix arithmetic overflow, and the documented
lower-32-bits-zero boundary caveat. The model stops on the latter instead of
claiming to reproduce unspecified hardware behavior there. It does not infer
an eight-byte hardware alignment requirement from the driver's allocation.

Both LLP source/destination enable bits are supported together. A nonzero next
pointer starts another fetch only after all bytes of the current block have
been delivered. Zero LLP terminates chaining; with chaining disabled the LLP
field is not followed. Partial source-only/destination-only chaining is explicitly
unsupported because it requires different address-reload semantics. Before data
movement, the block validator also rejects unsupported widths, bursts, DONE,
writeback-related CTL_HI flags, gather/scatter and invalid address spans.

## State and failure behavior

Each step performs at most one descriptor read or one data read/write beat.
There is no unbounded host loop over a guest-controlled list. Cyclic descriptors
continue one bounded step at a time and can be stopped by the caller; the model
does not invent a physical maximum chain length or a cycle-error register.

Fetch WAIT retains the fetched-word count and resumes at the same word.
Fetching or validating a descriptor cannot start its data transfer until the
complete control prefix is available and supported. A fetch fault or unsupported
descriptor terminates execution without converting it to successful completion.
Previously delivered blocks remain delivered. The block object retains its last
completed state until a subsequent descriptor is accepted. `words[]` is fetch
scratch, not a hardware register snapshot; a controller must qualify an event at
the block-completion transition before fetching the next descriptor.

Object reset discards pending fetch/transfer staging and preserves callback
bindings; it cannot undo writes or consumed peripheral data. This does not
establish PCI/LPSS reset behavior. Start while active or with an invalid pointer
fails without replacing the active object.

There is deliberately no interrupt callback in this primitive. Controller logic
must connect real block/transfer transitions to the existing interrupt bank with
the documented INT_EN and channel rules. No successful interrupt, channel-enable
clear, status writeback or register readback is fabricated here.

## Validation and remaining work

`vmm/tests/test_intel_idma_chain.c` first failed because the API did not exist,
then passed after implementation. Tests exercise real byte movement through
two memory-backed descriptors above 4 GB, fetch stalls, first/second-descriptor
faults, mapped-memory boundaries, DONE/partial-chain rejection, the 4 GB pointer
caveat, alignment, arithmetic overflow, restart rejection, reset and a cyclic
list. They also assert at most one backend operation per step and no duplicated
data after completion. The tests are synthetic component evidence, not original
Google driver integration.

The native build includes this test alongside the block and interrupt-bank
tests. Next work is the guest-visible channel register/lifecycle model: descriptor
start, programmed versus active progress, enable/disable, suspend/drain, validated
handshakes and actual completion/error qualification. SSP FIFO integration,
GSPI capabilities, PCI/ACPI routing and i915 remain incomplete. The original
ChromeOS graphical-login milestone is not achieved by these transfers.

Validation: the full native Windows suite completed with process exit 0 and
`logs/native-suite-intel-idma-chain.exit` value 0. Its matching log ends with the
full-suite success message and records passing chain, block and interrupt-bank
tests. Fresh `cros-box-installed-tpm.log` and
`fresh-20261117-regression-boot.log` both contain `localhost login:`. Existing
STRAP0/ASF01 stops and TPM, firmware and original-kernel regressions passed.
These runs protect the existing Gumboz baseline; they do not exercise the new
chain executor from an original Google driver.

The subsequent [channel-control audit](intel-idma-channel-controls.md) records
the original start/stop write sequences, the poll-timeout path and the documented
delayed global-disable readback needed by the next register layer.
