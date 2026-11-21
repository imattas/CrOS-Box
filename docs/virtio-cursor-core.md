# VirtIO cursor resource state

The resource core now owns one 64x64 cursor snapshot for scanout zero.
This is independent of the unavailable guest renderer and Intel register
contracts. It is not yet connected to cursorq or the Windows presenter.

## Behavior

Update validates the resource dimensions and hotspot, then copies its actual
host pixels. It records the resource format, position and hotspot. Position
words are preserved without clipping or interpreting their sign. Move changes
only position: a later resource transfer cannot silently change the cursor
shape. A new update snapshots those new pixels. Resource ID zero hides the
cursor and clears its snapshot; reset also clears all cursor state.

Inspection exposes the raw snapshot only when visible, with exact output
length and existing host-buffer alias protections. All eight existing
resource formats are preserved; no alpha conversion/compositing is performed.
The fixed snapshot uses 16 KiB of additional core storage, separate from the
resource and scanout allocation budgets.

Destroying a currently referenced cursor resource is explicitly unsupported
until hide/replacement. This is a model boundary, not an asserted protocol
requirement. Unknown resources, nonzero scanout indices, wrong dimensions,
invalid visible hotspots and unsafe output buffers fail without changes.
No cursor command is acknowledged by these internal APIs.

## Evidence and integration plan

[VirtIO 1.2 sections 5.7.6.6 and 5.7.6.10](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html)
define the 64x64 resource, prior completed transfer, shape update and
position-only movement.

The original Eve ca5ac6161115 virtgpu_plane.c transfers and waits for a new
cursor resource before submitting the update. Its hide path supplies ID zero.
virtgpu_vq.c queues one output scatterlist and zero input scatterlists for
cursorq; therefore the control queue's normal response-buffer assumption
cannot simply be reused. The standard names an OK_NODATA response, while
this exact driver supplies no writable response buffer. Integration must
respect the original descriptor chain and publish completion without writing
outside it, rather than fabricating a response destination.

Pinned source hashes:

- virtgpu_plane.c: 395f2885a775a4d2928028be37f4f24829cf28948babf0301d11bcc239963fa1
- virtgpu_vq.c: 3f3a3a6188ca5f9eeaf034a251bfac7d06834c1a02b2e9286bc655dcae0dcb34
- virtio_gpu.h: cfdb9af2077cd435adc367532bbaff5bcac324bd2ce7d0945ab252bad02d2692

These files are original published source, not modified guest binaries.
The next implementation step is cursorq dispatch with real used-ring
publication and IRQ handling, followed by pixel compositing/presentation and
an original-driver cursor test. Cursor support does not fix Eve's missing
VirtIO Mesa renderer.

## Validation

The new test initially failed to compile because the cursor API did not exist.
After implementation, focused compilation with warnings as errors passed.
Tests cover transferred pixels, snapshot stability across subsequent transfers,
movement, replacement, hide, all formats, hotspots, resource lifecycle,
malformed calls, unsafe outputs and reset.

Four temporary source mutations (dropped snapshot copy, lost hotspot,
retained reset state and allowing live-resource destruction) were rejected by
the focused test. Clang static analysis reported no diagnostics.

The test is included in the native Windows build. The full native suite exited
0 and emitted its final success marker in logs/native-suite-virtio-cursor-core.log.
Both freshly generated Gumboz boot logs contain original init, dm-verity,
TPM readiness and serial login. Existing STRAP0/ASF01 stop regressions passed.
The [evidence manifest](virtio-cursor-core-evidence.json) records source hashes,
the suite hash and preserved copies of both boot logs. No new original-guest
cursor or graphical-login result exists.

Follow-up: the [cursor queue adapter](virtio-cursor-control.md) now connects
requests to real transport completion in host tests. It remains separate
from the live WHP dispatcher pending Windows presentation support.
