# Original Eve UI: live rendering failure

The 2026-11-21 live diagnostic establishes a userspace rendering dependency,
not a missing kernel DRM device. Original Chrome authenticates
`/dev/dri/card0`; the diagnostic also lists `card0` and `renderD128`. Chrome's
GPU process then reports failed Mesa loads for `virtio_gpu_dri.so` and
`kms_swrast_dri.so`, followed by `EGL_NOT_INITIALIZED` and GPU-process exit.
No graphical login or successful browser rendering was observed.

## How the evidence was captured

The run reused the original Eve kernel, verified ROOT-A, existing target/TPM
pair and the explicit virtual Eve userspace profile from `6ce6a4a`. Its kernel
command line used a diagnostic `/bin/sh` as initial init. That shell started
a delayed observer, then executed the original `/sbin/init`. The observer read
service state, DRM nodes, process information and current UI/Chrome/system logs
into `/dev/kmsg`. It did not change a guest binary, root file or firmware byte.

This is an instrumented startup, not the clean normal-init regression. The
normal-init regression from the preceding commit remains separate evidence.
The host exited at its configured time limit with status 0; that status means
the diagnostic finished, not that Chrome succeeded.

The captured Chrome errors carry this boot's wall-clock timestamps and process
IDs. They are not the older 512 MiB OOM logs. The Windows device trace completes
GET_DISPLAY_INFO; it does not establish browser rendering or scanout. In the
normal-startup run the Win32 presenter remains alive through the VM deadline,
but no scanout command reaches it before the UI service exits. Cleanup then
destroys the window as part of normal VM teardown. The dedicated modetest and
frecon tests keep a guest scanout active, so their successful captures do not
contradict the black normal-startup capture. The
earlier original modetest/frecon pixel tests remain valid but separate.

## Original image inventory

The original recovery ROOT-A contains only `iris_dri.so` under `/usr/lib64/dri`.
Its Vulkan ICD directory contains only `intel_icd.x86_64.json`. There is no
`/opt/google/chrome/swiftshader` directory. ANGLE's existing SwiftShader strings
are insufficient evidence of a usable software renderer. No missing library
has been injected, and the VM does not advertise an unimplemented renderer.

The original `/etc/init/ui.conf` provides a `CHROME_COMMAND_FLAG` override for
diagnostic browser commands. Any experiment using this interface must verify
the actual browser arguments and remain distinct from default startup.

Two Upstart restart probes did not demonstrate argument propagation. The
argument audit showed plain `session_manager`; its attempted `initctl get-env
--job` query was rejected as an invalid option. Those probes are inconclusive
about SwiftShader. A subsequent diagnostic stopped `ui` and invoked the original
session manager directly with `--chrome-command` carrying `--use-gl=angle
--use-angle=swiftshader`. Shell tracing, the process listing and Chrome's changed
error path establish that this invocation applied the flags. SwANGLE then failed
Vulkan initialization with error -9 and `EGL_NOT_INITIALIZED`. This is a failed
software-renderer integration test, not proof that a specific absent library
alone explains the Vulkan failure.

Disabling GPU rendering is not an established fallback either: the matching
[Chrome 126 GBM surface factory](https://chromium.googlesource.com/chromium/src/+/126.0.6478.132/ui/ozone/platform/drm/gpu/gbm_surface_factory.cc)
returns null from `CreateCanvasForWidget` and reports that software rendering is
unsupported on that platform. This source observation does not replace a guest
test, but rules out assuming that ordinary software canvas output is implemented.

For context, the [R126 release source's session-manager exit-code enum](https://chromium.googlesource.com/chromiumos/platform2/+/d7d48dc17219e1418950d6322c43d32698caebef/login_manager/session_manager_service.h)
maps status 2 to `CHILD_EXITING_TOO_FAST`. This is a pinned release-branch
reference, not independently proven exact source provenance for the installed
binary. The original guest's missing-library and EGL errors are the direct
evidence of the rendering failure.

## Validation scope

This investigation changes documentation/evidence only, not the VM device
model. It does not rerun or claim a new full Windows compatibility result. The
preceding full suite at `6ce6a4a` passed, including both Gumboz serial-login
paths. STRAP0 and ASF01 handling is unchanged.

Exact commands, log hashes, source references and image inventory are retained
in [the diagnostic evidence manifest](eve-ui-rendering-evidence.json). No
proprietary image, library or generated boot log is committed.

## Next engineering decision

The VirtIO transport now has an explicit configuration-change notification
path: a genuine display/EDID topology change advances `config_generation`, sets
`VIRTIO_GPU_EVENT_DISPLAY` in `events_read`, and raises the existing PCI
interrupt (ISR bit 1). The guest acknowledges the device event through
`events_clear` and clears the latched transport cause by reading the ISR. The
fixed one-scanout profile does not invoke it automatically. The
normal-startup failure is a late `virtio_gpu` module load, not an unreported
hotplug transition, so generating an event on a timer would fabricate hardware
behavior and would not establish graphical login.

Before adding VirGL or more display commands, establish an original Google
image with both a usable virtual-GPU kernel driver and matching userspace
renderer, or establish a working rendering path already packaged in this image.
Adding host VirtIO commands cannot install the libraries missing from Eve's
unchanged root filesystem. A limited directory inventory of the other local
Link, Hatch and Zork recovery images found no SwiftShader directory or obvious
VirtIO Mesa module in the inspected paths; it is not an exhaustive library or
driver-capability audit. An image switch needs positive evidence, not another
assumption based solely on its kernel configuration.

Intel emulation matching Eve's packaged `iris` renderer remains an independent,
substantial alternative. Neither that alternative nor the current VirtIO path
is a demonstrated graphical login. The overall project goal remains active.

The [original Eve VBT audit](eve-vbt-provenance.md) now establishes a matching
display-table payload in all three AP firmware regions and acceptance by the
matching i915 source validator. This supplies configuration provenance, not
an attached Intel GPU or a solution to VirtIO's missing renderer.

Follow-up: the [complete ROOT-A pathname and selected ELF export audit](renderer-tree-audit.md)
closes the earlier selected-directory coverage gap across the four preserved
images. It distinguishes packaged virglrenderer server libraries from a guest
DRI driver and finds no new compatible guest renderer.

The [subsequent public-profile audit](renderer-profile-audit.md) found explicit
virtual/software renderer settings for the excluded Flex target and generic
development profiles, but no validated replacement recovery image. It also
identifies original i8042 keyboard support as an independent implementation
opportunity; VirtIO input is disabled in Eve's original kernel.
