# Original Eve pixels in a native Windows window

The opt-in `--virtio-gpu-2d --display` path presents the actual VirtIO scanout
snapshot through Win32 GDI. Google's original Eve kernel, `virtio_gpu` module
and `/usr/bin/modetest` produce a 1024x768 SMPTE color-bar image in that window.
The original `/sbin/frecon` also renders diagnostic terminal text through it.
This is original-driver/userspace display output under diagnostic init, not a
ChromeOS graphical login or a completed Eve installation.

## Implementation contract

`win_display.c` owns a top-down 32-bit BGRX copy of host scanout pixels. It has
no access to guest RAM, DMA, PCI state or command completion. The VM thread
serializes GPU execution, snapshot copying, window messages and painting.
Existing periodic WHP cancellation allows the message pump to run even when
the guest is idle. No additional execution thread touches the GPU core.

After successful resource unref, scanout selection or flush, the Windows
backend copies the current scanout into the presenter. A disabled scanout or
device reset clears the window to black. Painting cannot cause a GPU command
to succeed: device work and its completion happen first. Presentation failure
stops the VM explicitly after reporting that boundary. Closing the window also
stops execution. Headless 2D and the stop-only probe remain available.

The presenter accepts the eight raw four-byte formats already supported by the
2D core (1, 2, 3, 4, 67, 68, 121, 134). It rearranges color bytes into BGRX and
discards alpha for the opaque primary output. Width/height must be 1..4096 and
the input length must match exactly. Unknown formats, missing pixels and invalid
dimensions fail. Window resizing stretches the existing frame with nearest
color sampling; it does not send a new monitor mode or display event to the
guest. The window class requests complete redraw on both resize axes.

## Evidence

The pinned Eve `include/uapi/linux/virtio_gpu.h` at kernel `ca5ac6161115`
defines the accepted format IDs and names; its SHA-256 is
`cfdb9af2077cd435adc367532bbaff5bcac324bd2ce7d0945ab252bad02d2692`.
The same revision's `virtgpu_plane.c` maps `DRM_FORMAT_XRGB8888` to
`VIRTIO_GPU_FORMAT_B8G8R8X8_UNORM` (format 2), which is the format both original
guest utilities actually use here. That source has SHA-256
`395f2885a775a4d2928028be37f4f24829cf28948babf0301d11bcc239963fa1`.
Original-image/kernel provenance remains in
[the control integration manifest](virtio-control-evidence.json).

Microsoft documents the top-down DIB convention and image transfer in
[StretchDIBits](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/nf-wingdi-stretchdibits)
and [BITMAPINFOHEADER](https://learn.microsoft.com/en-us/windows/win32/api/wingdi/ns-wingdi-bitmapinfoheader).
The regression captures the real window with
[PrintWindow](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-printwindow),
which asks the owning application to render into the destination context.
The capture harness uses the actual Win32 client rectangle, so assertions remain
valid when the host constrains the window below the guest's preferred 1024x768
mode. It does not read emulator pixel buffers to produce its screenshot.

`test_win_display.c` renders all eight formats through the same window paint
path into a GDI bitmap, checks channel order and vertical orientation, verifies
ownership of copied input, rejects malformed frames without replacing the
previous frame, and checks clearing, resizing, close and recreation. Two compiling mutation
controls (swapped red/blue and inverted DIB height) fail these tests. Clang
static analysis reports zero diagnostics for the presenter.

`test_eve_display.py` hashes the original image and kernel before and after
the run. Original modetest keeps its scanout alive while original `sleep` delays
the newline that releases its stdin wait. The test captures the window owned
by that VM process and checks sampled color-bar values and orientation. It
requires original DRM initialization and modetest exit 0. Captured BMP and raw
logs remain under ignored `logs/`; no guest binary or image is committed.

Its frecon test uses original tools to mount ephemeral `/run` and `devpts`,
starts the original frecon with `--enable-vts --no-login`, and waits for its
`/run/frecon/vt1` PTY link. It captures the window before and after an original
shell writes `ORIGINAL_FRECON_DIAGNOSTIC` to that terminal. The captured image
shows that text at the top left; the regression checks new glyph pixels and
unchanged black pixels below the text region. This is diagnostic text, not a
login prompt, keyboard input forwarding, or a normal ChromeOS service launch.
The renderer remains alive until the host's diagnostic deadline.

An earlier frecon probe successfully queried the mode (`1024 768`, exit 0).
A daemonized rendering attempt then failed to open a PTY because diagnostic
init had not mounted devpts; the daemon parent's exit 0 was not renderer
success. Mounting devpts with the original guest command resolved that missing
diagnostic environment. Frecon still reports `Unable to open drm_master_relax`
in this configuration, but the recorded real framebuffer updates and window
pixels establish its drawing path despite that message.

An initial capture harness incorrectly passed a DC in a direct cross-process
message; that failed and was replaced with PrintWindow. The next assertion
incorrectly required more than 20 unique colors; the original SMPTE pattern has
13. The final test uses observed sample colors at fixed positions from this
pinned original utility, not an arbitrary minimum palette size. The captured
image was also visually inspected.

## Final validation

Final validation: the complete native Windows suite passed with exit 0 and
its final success marker in `logs/native-suite-win-display-final.log`. Its
three display integration tests passed in 47.546 seconds. Both Gumboz baseline
logs retain original init, dm-verity, TPM readiness and serial login. The final
run includes resize redraw handling and the frecon regression; an earlier full
run also passed before those final additions. Exact commands, source/build
hashes, captured-image hashes and baseline hashes are recorded in
[the evidence manifest](windows-scanout-evidence.json).

## Remaining work

The subsequent [PS/2 input path](ps2-keyboard.md) provides original atkbd/evdev
events for supported keys; complete input coverage remains unfinished. Hardware
cursor commands, accelerated 3D and dynamic display events remain unimplemented.
The [Eve userspace profile](eve-userspace-profile.md) establishes configuration
selection and normal GPU-driver loading, but [userspace rendering](eve-ui-rendering.md)
and installation finalization remain unresolved. Preserve Gumboz's serial-login baseline and
the explicit STRAP0/ASF01 stops. Visible color bars do not demonstrate Chrome,
authentication, graphical login, or firmware Verified Boot.
