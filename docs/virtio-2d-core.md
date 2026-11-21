# VirtIO GPU 2D resource and scanout core

Follow-up: the [cursor resource core](virtio-cursor-core.md) adds a separate
64x64 pixel snapshot and position lifecycle. It does not yet implement
cursorq packets or Windows cursor presentation. The text below retains the
original resource/scanout checkpoint's scope.

Follow-up: [control-packet integration](virtio-control-integration.md) now wires
this core into opt-in `--virtio-gpu-2d`. The original Eve driver initializes and
creates DRM nodes in a diagnostic boot. The text below records the preceding
component checkpoint; the stop-only probe remains available separately.

This checkpoint implements the memory/state operations needed behind the GPU
control queue. It does not change the WHP probe or acknowledge any guest GPU
command. The original Eve driver still stops at GET_DISPLAY_INFO. Keeping the
resource core separate allows memory correctness to be verified before a packet
handler publishes completions or signals interrupts.

## Implemented behavior

`virtio_gpu_2d.c` owns host resource storage independently of guest backing RAM:

* Create bounded resources with nonzero unique IDs, dimensions and one of the
  eight standard 32-bit UNORM formats. Allocation is real, initially zeroed to
  avoid exposing host memory. Format bytes remain unconverted.
* Attach a copied scatter/gather list. Validate each guest range and an explicit
  owner DMA policy before accepting it. No address translation or permissive
  fallback is inferred. Detach releases the list without destroying pixels.
* Transfer nonempty rectangles from the concatenated backing list. The source
  begins at the explicit byte offset, advancing by resource width times four
  bytes per row. Destination placement uses the rectangle's x/y coordinates.
  Fragment boundaries need not coincide with pixels or rows.
* Stage the complete source rectangle before touching resource pixels. A later
  DMA-policy or boundary failure therefore leaves all previous pixels intact.
  Source guest RAM is never modified by these operations.
* Select a rectangle of a resource for scanout zero and snapshot its pixels into
  a host presentation buffer. Transfers subsequently change resource storage;
  flush copies only the intersection with the selected rectangle into the
  presentation buffer. A valid flush of a resource with no selected scanout has
  no presentation work to perform.
* Disable the scanout with resource ID zero. Unreferencing its resource disables
  it as well. Reset releases all resources, backing lists and presentation
  storage; reused IDs have fresh zeroed allocations.

Frame inspection returns raw pixel bytes and width, height, format and resource
ID. It does not create a Windows window or assert that pixels reached a physical
display. Snapshot-on-selection and flush-copying are the core's host storage
strategy, not a claim that physical GPUs use that implementation.

## Limits and ownership

The core supports 32 resources, dimensions up to 4096 by 4096, 4096 backing
entries per resource, and one scanout. A caller-supplied pixel budget is bounded
to 64 MiB; the scanout buffer has a separate budget of the same size. These are
implementation limits, not undocumented Chromebook hardware values.

Zero-size rectangles/entries, replacing an attached list without detaching,
unsupported formats, invalid IDs, excessive sizes, overflow and inaccessible
memory fail explicitly. A short backing list may be attached, but transfers
outside its extent fail. Readback requires the exact output size and rejects
aliasing guest RAM or internal storage. Input backing arrays must also be
host-owned and disjoint. Boolean failure has no state or output effects; it is
not yet a wire-protocol error response.

The owner must serialize execution, RAM access and the pure DMA policy across
each call. DMA policy must exclude protected areas, including virtqueue metadata.
The constructor requires that policy; the core has no knowledge of PCI bus
mastering or queue locations. The eventual PCI owner must enforce those gates.
No migration, concurrent access, IOMMU, cursor, EDID, VirGL, blob, fence or packet
semantics are inferred by this library.

## Evidence

[VirtIO 1.2 section 5.7](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html)
defines host resources, scatter/gather backing, transfers, scanout selection,
flush and ID-zero disabling. The scanout rectangle must fit its resource.

The pinned original Eve kernel revision `ca5ac6161115` supplies the actual
command layouts and all eight format IDs in
[`virtio_gpu.h`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/include/uapi/linux/virtio_gpu.h).
Its `virtgpu_vq.c` constructs create, attach, detach, transfer, scanout and flush
requests. `virtgpu_plane.c` submits the explicit source offset independently of
the destination rectangle. The original driver's request shapes remain the
future packet handler's contract.

The transfer addressing interpretation is cross-checked with the pinned
[QEMU v9.2.0 implementation](https://github.com/qemu/qemu/blob/v9.2.0/hw/display/virtio-gpu.c):
source offset plus row stride, destination rectangle placement. This is a
reference implementation, not hardware evidence or the CrOS-Box runtime.
CrOS-Box uses bounded 64-bit source arithmetic and staged copies rather than
copying its implementation. Source hashes are in the
[evidence manifest](virtio-2d-core-evidence.json).

## Tests and evidence category

`test_virtio_gpu_2d.c` covers actual fragmented transfers with source offsets
different from destination coordinates; a late DMA failure; source immutability;
partial flush intersections; frame metadata; all supported formats; resource
count/budget limits; short and invalid backing; host/guest alias rejection;
invalid dimensions/rectangles; detach, unref, disable, and reset with an active
scanout. An independent flat-array oracle checks every nonempty rectangle of
a 5x4 resource at every valid backing offset across three unaligned fragments.

The test was written before implementation and failed for missing functions.
After implementation it passed. Three compiling mutation controls were
rejected: ignoring source offset, skipping a changed DMA policy, and flushing
pixels outside the requested rectangle. Clang static analysis reported no
diagnostics. The test is included in the native Windows build/suite.

These are **component correctness** results. Original-driver integration remains
the separately recorded [first-command diagnostic](eve-virtio-driver.md).
There is no new DRM, original-guest scanout, or graphical-login evidence here.

The full native Windows suite passed with process exit 0, companion `.exit` 0
and the final success marker in `logs/native-suite-virtio-2d.log`. Both newly
generated Gumboz baseline logs retain original init, dm-verity, TPM readiness
and serial login. The original Eve module diagnostic still reaches its exact
unsupported GET_DISPLAY_INFO stop; both AMD stop regressions remain passing.
The final extended component test, including reset with an active scanout,
also passed independently. The evidence manifest retains these log hashes and
the final component-test executable hash.

## Next integration dependency

Implement a control-packet decoder and a completion preflight/commit boundary
using this core. Validate the complete request and writable response/used-ring
destinations before committing resource effects. A failed completion DMA must
not cause a resource operation to be applied again on retry, and a fence must
not be acknowledged before its operation finishes. Then connect an actual
display configuration and Windows presenter, return GET_DISPLAY_INFO from
that configuration, and run the original Eve module through real commands and
interrupt handling. Keep unknown commands explicit and preserve both AMD stops.
