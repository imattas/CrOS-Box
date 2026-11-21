# Original ChromeOS VirtIO GPU candidate

The user selected VirtIO GPU as the next graphics direction. The existing
Gumboz baseline and tested Intel components remain preserved; neither image
nor guest software is being patched to add a driver.

## Exact-image findings

| Original image | VirtIO GPU packaging |
| --- | --- |
| Gumboz/Zork 16805.36.0, kernel 6.6.143 | Disabled in original configuration |
| Hatch 16836.33.0, kernel 5.15.213 | Disabled in original configuration |
| Eve 15886.44.0, kernel 5.4.275 | `CONFIG_DRM_VIRTIO_GPU=m`; original driver file present |

Gumboz evidence is in `gumboz-graphics-config-inventory.json`; Hatch's extracted
configuration is `downloads/hatch-installed-config.txt`. The newly inspected
Eve image is pinned in [the inventory](eve-virtio-inventory.json). Its original
`virtio-gpu.ko` is 118,816 bytes, SHA-256
`6da34b998b1fd064f66bb5b8b9b998d850845dbae5efa2a2914ab9eef21a80be`.
Both indexed module dependencies, `virtio_dma_buf.ko` and `ttm.ko`, were read
and hashed from the original root filesystem. VirtIO core, ring, and PCI
transport appear in `modules.builtin`. `modules.alias` maps GPU device type
16 to `virtio_gpu`.

The module filename has a hyphen (`virtio-gpu.ko`), while its alias uses an
underscore (`virtio_gpu`). An underscore-only filename search misses it.
The initial ad-hoc inventory exposed this difference; the retained tool checks
both forms and verifies actual payload files as well as module indexes.

These are packaging results, not module loading, DRM initialization, graphics
userspace compatibility, or successful boot. No modules were injected or copied
into another image. A module built for Eve cannot be assumed compatible with
Gumboz's different original kernel.

## Why pursue this target

The [OASIS VirtIO GPU specification](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html)
defines resource creation, guest-memory backing, transfers, scanout, and
completion fencing. This supplies a documented virtual-device protocol.
Engineering assessment: implementing its basic display path should be more
tractable than reproducing a physical Intel or AMD GPU's entire interface.
That does not establish that a 2D-only implementation can run the original
ChromeOS compositor, or eliminate the need for PCI transport, virtqueues,
DMA validation, interrupts, display presentation, and possibly 3D support.
Do not advertise acceleration or other optional features until implemented.

## Prerequisites and next action

The [existing Eve boot evidence](eve-candidate-evidence.json) records an
original recovery-kernel stop at OSVW ID-length MSR `0xc0010140`, before NVMe
discovery. Conditional HWCR operations also exist in its original AMD source,
but that probe did not reach them. This driver inventory does not resolve
that CPU contract or demonstrate an installed Eve system.

The subsequent [native WHP CPU-contract probe](eve-cpu-contract.md) confirms
an OSVW advertisement/MSR mismatch and tests an isolated one-bit advertisement
mask. It also identifies the independent HWCR dependency; production CPU
behavior and original Eve boot remain unchanged.

Follow-up: the [opt-in reduced AMD capability profile](eve-conservative-cpu.md)
now lets the original Eve recovery kernel discover NVMe and start `/init` and
headless frecon with WHP architectural faults. This is recovery-only evidence;
the historical stop above still applies to the unmodified default CPU policy.

Next audit the original Eve kernel's required CPU behavior and the virtual
CPU's advertised features, then establish a consistent boot path. In parallel
with that engineering direction, pin the Eve VirtIO driver and graphics
userspace requirements before selecting the device's feature set. Preserve
explicit stops rather than manufacturing CPU values or GPU completion.
If CPU execution remains evidence-blocked, another original image with a
packaged VirtIO driver is needed; a generic ChromiumOS or container-VM config
alone is not evidence about a Google recovery image.

## Reproduction

From the repository root:

```powershell
.venv-tools/Scripts/python.exe vmm/tools/inspect_virtio_image.py images/chromeos_15886.44.0_eve_recovery_stable-channel_mp-v5.bin --sha256 3931aa759548795818b08498946c16e5467be21ca98b83d4c3104beb15c8bb78
```

The read-only tool validates the image hash and both GPT copies, extracts the
packaged config, checks module indexes, and hashes the driver and its indexed
dependencies. The Eve run passed; a deliberately wrong expected image hash
was rejected. No new guest boot accompanied this inventory.

The preceding Intel MMIO work is committed at `3389c7a`; its complete Windows
suite passed, including both original Gumboz serial-login paths. This
source-only inventory does not alter that runtime or require repeating its
suite. VirtIO GPU emulation and original ChromeOS graphical login remain
unimplemented/unproven, respectively.
