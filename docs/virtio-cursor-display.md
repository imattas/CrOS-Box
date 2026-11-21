# Original Eve cursor presentation

The Windows WHP dispatcher now sends cursorq requests to the existing atomic
cursor adapter. After a successful device operation and used-ring publication,
the Windows presenter copies and composites the resulting cursor snapshot.
UPDATE, MOVE and hide use real transferred resource pixels and stored position;
presentation does not manufacture a fence or interrupt completion.

This extends the [cursor adapter](virtio-cursor-control.md). It does not supply
a guest renderer, host mouse input, Chrome's graphical login, or firmware boot.

## Pixel contract and evidence

The presenter supports the original Eve path: a 64x64 BGRA cursor, with
premultiplied alpha, clipped against the scanout before scaling. Positions are
interpreted as signed 32-bit coordinates and the hotspot is subtracted in
64-bit arithmetic. Each paint starts from the untouched scanout, preventing
trails and repeated alpha accumulation. Hide and device reset discard the
presenter snapshot. Allocation failures retain the old frame and return false;
unsupported formats and invalid dimensions/hotspots fail explicitly.

The initial format-1-only implementation failed an original guest test. The
source distinction matters:

- Eve's pinned [virtgpu_plane.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/virtio/virtgpu_plane.c)
  exposes an ARGB8888 cursor plane and waits for the resource transfer before
  sending UPDATE. It sends the CRTC position, framebuffer hotspot and resource.
- Its [virtgpu_gem.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/virtio/virtgpu_gem.c)
  creates **all dumb resources as XRGB8888**, including the cursor buffer.
  Thus this actual cursor uses resource format 2, not format 1.
- [QEMU 8.2's published VirtIO GPU implementation](https://github.com/qemu/qemu/blob/v8.2.0/hw/display/virtio-gpu.c#L44)
  copies the raw four-byte cursor pixels, rather than stripping the fourth byte
  according to the XRGB resource tag. This is implementation interoperability
  evidence, not an AMD hardware claim. No QEMU VM is used by CrOS-Box.
- Eve's pinned [drm_blend.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/drm_blend.c)
  documents the default premultiplied-alpha convention. The presenter blends
  each channel as `source + round((255-alpha)*destination/255)` and clamps it.

Accordingly the presenter accepts resource formats 1 and 2 with the same BGRA
cursor bytes. Primary scanout format 2 still ignores its unused fourth byte.
Other cursor resource formats remain explicit unsupported presentation cases;
the resource core's broader raw-storage support is not a presentation claim.

## Tests and actual guest evidence

`test_win_display.c` checks actual GDI output: alpha, hotspot, negative and extreme
coordinates, clipping, movement without trails, format-2 cursor alpha, invalid
size/format/hotspot/null inputs, hide and reset. Three deliberate mutations
(missing blend, missing hotspot subtraction, rejecting dumb cursor format)
were rejected by assertions. Clang analysis reported zero diagnostics.

`test_eve_display.py::Display.test_original_cursor` boots the original Eve kernel
and verified recovery ROOT-A twice using diagnostic `init=/bin/sh`. It invokes
the original `/usr/bin/modetest`, first without and then with `-C`, and captures
the actual Windows window. It checks two moving 64x64 translucent squares
against the independently captured original SMPTE background, including every
changed pixel's blend and absence of trails. UPDATE and repeated MOVE commands
are logged on queue 1; source kernel/image hashes must remain unchanged.

The observed cursor consists of `0x77` bytes. The published libdrm reference
[modetest.c](https://chromium.googlesource.com/chromiumos/third_party/libdrm/+/728dfa9dbeeb013e5a26c24f4372a16eace99c5e/tests/modetest/modetest.c)
selects `UTIL_PATTERN_PLAIN`, and its
[pattern.c](https://chromium.googlesource.com/chromiumos/third_party/libdrm/+/728dfa9dbeeb013e5a26c24f4372a16eace99c5e/tests/util/pattern.c)
fills that pattern with `0x77`. This is a corroborating pinned reference, not
proof of the exact build source for Eve's installed modetest binary.

The focused original-guest regression and full native Windows suite passed.
The suite exited 0 with its terminal success marker; both fresh Gumboz baseline
logs contain original init, dm-verity, TPM readiness and serial login. The
STRAP0 and ASF01 stop regressions also passed. Results, commands, reference hashes
and preserved baseline hashes are recorded in the
[evidence manifest](virtio-cursor-display-evidence.json). The cursor guest test
is diagnostic display integration, not normal Chrome startup or interactive
mouse input.

## Remaining dependency

Eve's original Chrome still lacks a usable renderer for this VirtIO device;
see [the original UI failure](eve-ui-rendering.md). Cursor success does not fix
the missing guest Mesa libraries. Gumboz's STRAP0 and ASF01 stops are unchanged.
The next independently testable display task is a documented pointer-input
device and Windows input routing, separately from the evidence needed for a
guest-compatible renderer.

The subsequent [original pointer-driver contract](eve-pointer-contract.md)
establishes the available PS/2 driver, its command/packet behavior, and the
separate AUX controller requirements. It does not yet add host pointer input.
