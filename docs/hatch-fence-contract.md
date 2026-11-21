# Original Hatch fence programming contract

`vmm/tools/trace_hatch_fences.py` executes the unchanged
`i965_write_fence_reg` body from kernel revision `a4b7ca125cbd` against recording
uncore services. All four source files are SHA-256 pinned. It extracts the
actual register and tiling definitions instead of copying their numeric values
into the tested function. Minimal host structs/services supply its environment.

This is source-execution evidence, not hardware emulation or execution of the
guest kernel binary. Posting reads record addresses; they do not fabricate
register values or claim physical completion.

## Observed driver contract

For the Gen9 fixture, each operation consists of five transactions:

1. Write zero to `0x100000 + 8 * fence_id`.
2. Posting read that lower register.
3. Write the encoded upper dword at lower register + 4.
4. Write the encoded lower dword.
5. Posting read the lower register again.

Disabled fences write both halves zero. For enabled fixtures, the low half
contains the page-aligned start, valid bit 0 and Y-tiling selector bit 1.
The high half combines the final page address (`start + size - 4096`) with
`stride / 128 - 1`. The original function rejects a stride not aligned to 128.
It is not a general validator of caller-supplied fence geometry.

The driver comment explains why disabling precedes its two 32-bit updates:
an intermediate partial fence must not be evaluated. Consequently, a future
device model cannot treat only complete 64-bit writes as the supported path.
The aperture's caller-provided `untiled` precondition must eventually be
derived from established fence state for the entire request.

## Register-count discrepancy (subsequently resolved)

`intel_ggtt_init_fences` selects 32 fences when an aperture is present and
graphics version is at least 7, except Valleyview/Cherryview. A vGPU-specific
override is a separate branch. This establishes what the non-vGPU Gen9 driver
expects, not a universal physical register count.

Intel's KBL Memory Views PRM, printed page 28 (PDF page 42), describes sixteen
FENCE registers. Preserve that mismatch. The source probe exercises IDs 0–31
as driver expectations; it does not declare the conflicting prose resolved.
The PRM does establish that external accesses within fenced regions use tiled
addressing, while internal clients use explicit surface parameters.

The subsequent [register-model investigation](gen9-fence-model.md) found the
explicit FENCE_0–FENCE_31 table in Volume 2c Part 1, pages 765–768. It agrees
with the driver and resolves which bank to model; the stale sixteen-register
prose remains recorded above.

## Reproduction and results

Run `python vmm/tools/trace_hatch_fences.py` with the pinned sources in
`downloads/` and clang available. The temporary host harness is removed after
execution. No guest image, firmware or root filesystem is changed.

1,728 cases passed: 32 IDs, disabled/X/Y selectors, three starts including the
top of the 4 GiB address space, three strides and two lengths. Independent
expected event arrays check register addresses, order and encoded values.
Negative controls verify that the original alignment assertion fires and that
omitting the initial disable write is detected.

No device model changed, so the native Windows/guest suite was not rerun for
this source-only evidence commit. The latest full passing run remains
`logs/native-suite-cml-gmadr.log`. There is no new i915 initialization, DRM or
graphical-login result.

Next obtain the applicable fence register field/readback/reset description,
reconcile the count discrepancy, and model the ordered register transitions.
Unknown fence state must continue to prevent an assumption of untiled access.
Tiled address conversion, overlapping-fence behavior, swizzling and posting
ordering require their own evidence; this probe does not establish them.
