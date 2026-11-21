# Gen9 fence state and linear aperture gating

New primary evidence resolves the fence-count discrepancy: Intel KBL PRM
Volume 2c, Part 1, printed pages 765–768 (PDF pages 793–796), explicitly lists
FENCE_0 through FENCE_31 at 0x100000–0x1000ff. This register-level definition
agrees with the pinned Hatch driver. The sixteen-register prose in Memory
Views is retained as a documentation inconsistency, not used as the bank size.

The reference specifies 64-bit RW state, zero full-reset defaults, inclusive
page bounds, pitch bits 42:32, Y/X selector bit 1 and valid bit 0. Bits 43 and
11:2 must be zero. X pitch must be a multiple of 512 bytes; Y uses 128-byte
units. It explicitly states that graphics reset preserves fence state, unlike
full reset. See `gen9-fence-evidence.json` for the document URL and hash.

## Implemented contract

`gen9_fences` models 32 registers with the aligned dword accesses used by the
original driver. Each accepted write updates real state immediately; reads
return the selected half. Disabling the low half removes the region while
retaining its other state. Updating the high half while disabled is supported,
so the original disable/read/high/low/read sequence works without inventing
atomic 64-bit behavior.

Reserved-bit writes, enabled inverted bounds, unsupported X pitch and enabling
overlapping regions are rejected without changing state. Overlap rejection is
an explicit unsupported configuration, not a claim about hardware error
reporting. Byte/word/qword accesses and trusted-mode behavior remain unsupported.
The owner must ensure no TXT restrictions are active before using this model.

The hardware flushes pending cycles when bounds change. This model has no
asynchronous pending-cycle engine: writes require the owner to establish that
all accesses are quiescent. It rejects writes when that precondition is false.
It never manufactures a completed flush. All access/reset/transfer calls must
be serialized. A full reset clears all fields; a graphics reset retains them.

The GMADR adapter now takes a fence-bank pointer instead of an `untiled`
boolean. It checks the entire normalized graphics-address interval before any
GGTT translation or RAM copy. Any intersection with an enabled fence is an
explicit unsupported tiled request. It also rejects malformed state, absent
bank pointers and host buffers/RAM overlapping the bank itself. Known unfenced
requests continue through the existing protected GGTT transfer path.

## Validation

Focused tests pass for all 32 slots, split writes, readback, disable/re-enable,
pitch/bound/MBZ rejection, overlap rejection, quiescence and both reset scopes.
Aperture tests verify requests crossing into a fence are rejected, accesses
outside it still transfer real bytes, graphics reset preserves the exclusion,
and explicit disable restores linear access.

The original-source probe now optionally routes its recording services into
the actual register model. 1,536 documented-layout cases pass with real state
updates, read services and aperture exclusion checks. The original 1,728-case
recording-only probe also passes. The difference excludes X pitch 128, which
the original function can encode but the hardware definition disallows. Both
modes retain the misaligned-stride and missing-disable-write negative controls.
The model-backed probe and focused tests are part of the native Windows suite.

The complete native Windows suite passed on 2026-11-20 with process exit 0,
recorded in `logs/native-suite-gen9-fences.log`. Both original Gumboz installed
serial-login paths and the additional reserved-memory boot reported TPM ready
and reached login. STRAP0/ASF01 explicit-stop tests remain passing. Log hashes
are in the evidence JSON. No Intel GPU is attached to the original guest;
this is component/source integration, not guest i915 initialization.

Next: implement evidence-backed tiled address conversion or keep those accesses
explicitly unsupported while connecting the linear path to a coherent PCI and
memory platform. Full hardware reset sequencing, TXT, asynchronous flushes,
swizzling, display, rendering and original-guest GPU initialization remain work.
