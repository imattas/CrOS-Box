# Kaby Lake linear plane pixel fetch

`kbl_plane_fetch_line` reads one source row from an explicitly supplied **active**
plane snapshot through the existing Gen9 GGTT and physical-memory policy. It is
a display data-path component, not a programmed display controller. No Intel PCI
function, new MMIO handler, original-guest driver initialization or graphical
login is provided by this change.

## Evidence and supported configuration

Intel Kaby Lake PRM Volume 2c Part 2, revision 1.17, defines these fields:

* `PLANE_CTL`, printed pages 562–569: enabled 32-bit 8:8:8:8, RGB/BGR order,
  linear tiling, zero rotation, disabled gamma/CSC/key/alpha operations.
* `PLANE_OFFSET`, pages 593–596: pixel X and line Y offsets, with size plus
  offset within the supported plane dimensions.
* `PLANE_SIZE`, pages 600–602: width and height encoded minus one; linear
  32-bit sources support up to 8192 pixels and 4096 lines.
* `PLANE_STRIDE`, pages 603–606: linear stride in 64-byte units, with the
  documented 32 KiB/8K-pixel maximum.
* `PLANE_SURF`, pages 607–609: graphics address through the global GTT,
  with a 256 KiB-aligned linear surface base.

The [manufacturer-authored PDF](https://kiwitree.net/~lina/intel-gfx-docs/prm/kbl/intel-gfx-prm-osrc-kbl-vol02c-commandreference-registers-part2_0.pdf)
is preserved locally as
`downloads/intel-gfx-prm-osrc-kbl-vol02c-commandreference-registers-part2_0.pdf`,
SHA-256 `542454f3c013ab291296b9fb26cbc9fe16c465783f7436fe43e728dcde01de8f`.
The web tool rejected its size; the existing local PDF was read with pypdf.
Printed page N is zero-based PDF page N+27.

The original Hatch kernel's
[plane source at a4b7ca125cbd](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/display/skl_universal_plane.c)
independently specifies 64-byte units for linear sources. The host source probe
compiles its unchanged `skl_plane_stride_mult` and `skl_plane_stride` functions
against explicit linear-framebuffer fixtures. This comparison establishes the
consumer encoding, not physical PCI identity or the whole original driver.

## Behavior

The caller supplies control, stride, size, offset and surface values that are
already active. Only enabled, linear, uncompressed, nonrotated 32-bit RGB sources
with the supported bypass controls are accepted. Both documented RGB/BGR orders
are accepted; bytes are returned unchanged, including the unused X byte. This
function does not perform color conversion, clipping, scaling or compositing.

The row address is surface + (Y offset + row) * stride + X offset * 4. Each
chunk goes through actual known/present GGTT entries, RAM bounds and a mandatory
read-access policy. Noncontiguous physical pages are supported. A staged row is
published only after every read succeeds, leaving trailing output bytes intact.
The path uses graphics addresses directly; it does not apply the CPU aperture's
fence-based detiling to the plane's explicitly linear surface.
Unknown or invalid PTEs, inaccessible physical memory, forbidden aliases,
insufficient output capacity, invalid geometry and unsupported controls fail
without publishing a partial row. Later calls observe changed memory and PTEs.
The owner must serialize the snapshot, policy, mappings and RAM throughout a call.

There is no implied vertical blank, completed flip, interrupt, reset or cache
invalidation. In particular, the PRM's double-buffer update and surface-write
arming rules are **not** implemented by assigning the snapshot. There is no
register-readback API. Full scanout additionally needs power, clocks, pipe/plane
state, DDB/watermarks, prefetch behavior and timing. The PRM requires 136 extra
PTEs beyond a displayed surface; this source-row fetcher neither speculates
beyond requested pixels nor establishes that full-display padding requirement.
Do not attach it as a complete plane engine without those additional contracts.

## Validation

The C regression first failed at the unimplemented fetch operation, then passed
with actual GGTT-backed reads. It tests panning, padded stride, noncontiguous
pages, one-pixel and 8192-pixel rows, byte-order preservation, changed RAM,
invalid/unknown PTEs, physical bounds, late-page policy rejection, malformed
fields, overflowing surface geometry, output capacity, aliases and null inputs.
The regression is included in `scripts/build-windows.ps1` and the complete Windows suite.
An added wide-row case specifically rejects failure in a later transfer chunk.
It catches a temporary mutation that publishes each chunk prematurely; the
earlier short-row case alone did not. A wrong-stride mutation and an incorrect
original-source hash are also rejected. The mutation sources are temporary and
are not retained as part of the implementation.

Run `python tools/trace_kbl_plane_stride.py` for the independent original-source
comparison. All 512 supported linear stride encodings produced correct real
GGTT-backed second-row bytes. The source hash is verified before compilation;
nonlinear helper paths abort rather than return invented values. This is a
host-side original-source fixture, not execution of Google's kernel binary.

The complete native Windows suite exited 0 with its final success marker.
Both original Gumboz installed-system paths reached serial login with original
init, dm-verity and TPM readiness. The Eve visible-console regression and
STRAP0/ASF01 stop tests passed. Static analysis reported no diagnostics.
The later-chunk test was expanded during the suite without changing production
code; the final focused binary and mutation controls passed separately.
Exact logs and source hashes are retained in the
[evidence manifest](kbl-plane-fetch-evidence.json).
No current guest uses the new pixel-fetch component. The next
display task is the documented plane shadow/active-state transition, driven by
an actual pipe timing owner; the next whole-GPU task still includes coherent
PCI identity, flush behavior and initialization. Existing VirtIO console support
does not supply these Intel-specific interfaces.

Follow-up: [the owner-driven plane latch](kbl-plane-latch.md) now supplies separate
programmed and active state with register-specific update rules. Its events still
require a pipe timing owner; it does not establish a running display controller.
