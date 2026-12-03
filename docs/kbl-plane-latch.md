# Kaby Lake plane shadow and active state

`kbl_plane_latch` adds an owner-driven, synchronous-update state machine around
the [linear source-row fetcher](kbl-plane-fetch.md). It models a bounded subset
of plane 1/A programming. It is not attached to WHP MMIO or a PCI GPU, and has no
clock generator, interrupt controller or original-guest integration.

## Register-specific contract

Intel KBL PRM Volume 2c Part 2 revision 1.17 distinguishes these update rules:

| Register | Address | Update point | Arming |
| --- | --- | --- | --- |
| `PLANE_CTL` | `0x70180` | Start of vblank or pipe disabled, after armed | Surface write or plane disabled |
| `PLANE_STRIDE` | `0x70188` | Same | Same |
| `PLANE_SIZE` | `0x70190` | Same | Same |
| `PLANE_OFFSET` | `0x701a4` | Start of vblank, pipe disabled, or plane disabled | No separate surface-write arming condition in its table |
| `PLANE_SURF` | `0x7019c` | Synchronous vblank, pipe disabled, or plane disabled | Its write arms the plane registers |
| `PLANE_SURFLIVE` | `0x701ac` | Reports the active surface base | Read-only |

References: printed pages 562, 593, 600, 603, 607–609 and 610–613 of
[Intel's manufacturer-authored PRM](https://kiwitree.net/~lina/intel-gfx-docs/prm/kbl/intel-gfx-prm-osrc-kbl-vol02c-commandreference-registers-part2_0.pdf),
SHA-256 `542454f3c013ab291296b9fb26cbc9fe16c465783f7436fe43e728dcde01de8f`.
The original local PDF remains the reference; printed page N is zero-based PDF
page N+27. All implemented registers have documented zero defaults. Construction
selects those defaults and takes the pipe's initial enabled state from its owner;
it does not claim a complete GPU soft reset or establish power readiness.

The pinned original kernel
[plane implementation](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/display/skl_universal_plane.c),
SHA-256 `dcbb9ff32102ce3f21032815666b3e8ebaa0e6ca6d1d0b99e83db308168a5d26`,
separates `skl_plane_update_noarm` from `skl_plane_update_arm`. It writes control
just before surface because control self-arms when the plane was previously
disabled. This corroborates the distinction between self-arming and immediate
activation. That driver path also writes position, watermark, key and auxiliary
registers that this component does not implement; it is not a complete driver
programming path. No original driver code executes in the new latch regression.

## State and observable effects

Supported DWORD writes update programmed state. For an enabled plane and pipe,
unarmed control/stride/size changes remain pending even across vblank. Offset
updates at vblank independently. A surface write arms pending changes; old
active values continue to drive source-row reads until the specified update
point. `PLANE_SURFLIVE` returns the active address, not the pending address.

When the active plane is disabled, offset and surface can update immediately;
control/stride/size still wait for their pipe update point after self-arming.
Stopping the pipe supplies a documented update point, but it does not manufacture
a flip-done interrupt. Fetches are rejected while the pipe is stopped or the
active plane is disabled. The model never derives a vblank event merely from a
register write; the owner must supply actual pipe events and PG1 readiness.

The fetch wrapper uses active state and actual GGTT-backed memory. An accepted
latch does not prove that memory is mapped: unknown PTEs still cause an explicit
fetch failure. Invalid accesses preserve both banks, and failed fetches preserve
their output. Output buffers and guest RAM cannot alias the state object.

## Explicit scope boundaries

Only the prior fetcher's linear, nonrotated, uncompressed 32-bit RGB controls,
including disabled control zero, are supported. Ordinary buffered-register
readback is not inferred from the existence of shadow storage and remains
unsupported; only documented live-surface reads are implemented.

All further writes while a surface update awaits an event are rejected. This
is an emulator scope restriction, **not** a physical busy bit, queue-depth claim
or hardware write-discard policy. It avoids assuming overwrite/queue semantics
for overlapping updates. Asynchronous flips, stereo selection, double-buffer
update suppression, command-streamer flips, other planes, positioning, scaling,
watermarks, prefetch, color processing, power transitions and live reset remain
unsupported. There is no interrupt acknowledgement or flip-completion signal.
Calls must remain serialized with owner state, memory and mappings.

## Validation

The regression initially failed on the missing stride-write operation. The
implemented version exercises disabled-pipe setup, running-pipe updates,
independent offset latching, unarmed size retention, surface arming, live
readback, enable/disable self-arming, pipe-stop application, rejected writes
during a pending update, aliases, invalid widths/fields, nulls and malformed
state. Real GGTT mappings contain distinct pixel patterns; tests observe the
old and new patterns on the correct side of an event. An unmapped live surface
must still fail fetching without publishing pixels.

Four temporary mutations are rejected: making offset depend on arming,
prematurely changing the live surface, self-arming all writes, and allowing
fetches on a stopped pipe. Static analysis reported no diagnostics. The test is
part of `scripts/build-windows.ps1` and therefore the complete native Windows suite.
The complete suite exited 0 with its final success marker. Both original Gumboz
installed-system paths reached serial login with original init, dm-verity and
TPM readiness. The Eve visible-console and STRAP0/ASF01 stop regressions passed.
Exact source/log hashes and the validation scope are retained in the
[companion evidence manifest](kbl-plane-latch-evidence.json).

Next connect an evidenced pipe clock/timing owner and establish missing register
readback, DDB/prefetch and interrupt contracts before exposing a guest plane.
Coherent GPU identity, GGTT flush, PCI attachment and rendering remain separate
requirements. These host-state transitions do not establish i915 initialization,
an Intel DRM device, a working scanout pipeline or ChromeOS graphical login.

Follow-up: [the progressive pixel-clock timeline](kbl-vblank-timeline.md) now
derives latch events from supplied clock ticks and an active timing snapshot.
Clock generation/startup and guest-visible timing registers remain unsupported.
