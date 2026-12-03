# Internal Gen9 forcewake handshake component

`gen9_forcewake` implements the request/acknowledgement portion of the
[source-backed contract](gen9-forcewake-contract.md). It is not connected to
PCI, WHP MMIO, or a GPU power controller. The original guest does not exercise
it yet. This scope deliberately excludes unknown reset values and power timing.

## State and ownership

The owner constructs a quiescent configured state, providing the known upper
GT acknowledgement scratch half. All requests, acknowledgements, and domain
readiness start clear in this explicitly selected state. Construction is not
a claim about any physical reset cause; it must not be used to reset a live
GPU. There is no hardware-reset entry point.

Each render, GT, and media domain has independent 16-bit requests,
acknowledgements, and a readiness flag. Aligned DWORD request writes apply
the upper 16 bits as enables for replacing corresponding low-half request
bits. Unselected bits retain their previous values. A request cannot make a
domain ready. Acknowledgements mirror requests only while the owner reports
that the domain is ready; otherwise they remain clear.

The owner must report readiness from its actual domain model, not simply set
it on every request. Completion of domain wake is the synchronization point
at which pending requests become acknowledged. The synchronous component
does not model message-channel delay after that point. A withdrawn request
clears its acknowledgement without claiming that the domain powered down.
Power-down is accepted only with no remaining requests and owner-confirmed
quiescence. This prevents the helper from discarding pending GPU work; the
owner remains responsible for tracking and draining that work. The helper
does not execute or mark commands complete.

Acknowledgement reads preserve configured GT scratch bits and return zero
in the render/media reserved upper half. CPU acknowledgement writes,
request-register reads, legacy register accesses, unaligned or non-DWORD
accesses, and unknown addresses fail explicitly. These failures are unsupported
emulator operations, not asserted hardware fault behavior. Calls reject
malformed state and output pointers that overlap the component. Rejected calls
preserve state and output. All calls and associated owner state must be serialized.

This is a deterministic, owner-driven handshake model, not a complete physical
power-management implementation. It does not yet enforce the driver domain
map or shadow-register exceptions on other MMIO devices. No PCI identity,
fuse values, ROM data, guest software, or Gumboz stop behavior changed.

## Validation

`tests/test_gen9_forcewake.c` is built and run by `scripts/build-windows.ps1`, which
is part of the full native Windows suite. It covers all three domains, delayed
readiness, request cancellation before readiness, fallback-bit independence,
all 16 mask bits, domain isolation, withdrawal versus power-down, quiescence,
GT scratch preservation, unknown accesses, widths/alignment, null/alias
arguments, malformed state, and failed-operation atomicity.

The test first failed with the unimplemented access operation, then passed
with the state implementation. Four temporary mutation controls were also
rejected: acknowledgement without readiness, ignoring the write mask,
power-down with pending requests, and dropping GT scratch bits. The mutated
sources were built in a temporary directory and were not retained.

The original `_MASKED_BIT_ENABLE` / `_MASKED_BIT_DISABLE` definitions were
checked in [the pinned register helpers](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/i915_reg_defs.h),
SHA-256 `c5509c56a2c197e3cfca6dac785f4cef8db0ae7767a8140d788118583e406949`.
Their field constructor is `(mask << 16) | value`; enable supplies the mask
as value, disable supplies zero. This is source comparison, not execution of
the complete original driver.

The full `powershell -NoProfile -ExecutionPolicy Bypass -File
scripts/test-windows.ps1` run passed with process status 0, exit-file value 0,
and the final compatibility-success marker in
`logs/native-suite-gen9-forcewake.log`. Both original Gumboz installed-system
paths produced `TPM ready` and `localhost login:` in
`logs/cros-box-installed-tpm.log` and
`logs/fresh-20261117-regression-boot.log`. The reserved-memory boot did too,
in `logs/reserved-top-regression.log`. The suite retained the GPU STRAP0 and
firmware ASF01 explicit-stop checks.

These guest runs exercise the preserved baseline, not the unattached
forcewake component. Component correctness does not imply original-driver
initialization, DRM availability, or graphical login.

The next integration dependency is an actual domain owner and MMIO dispatch
with applicable shadow-register exclusions, followed by the coherent Intel
PCI/chipset profile. Unknown physical reset and CPU acknowledgement-write
semantics remain unsupported.

Follow-up: [unified BAR0 dispatch](cml-graphics-mmio.md) now routes the known
wake, fence, and GGTT blocks. It does not attach a PCI function, implement
shadowed register effects, or supply the actual domain power owner.
