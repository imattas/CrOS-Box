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

The recovery CPU prerequisite has now been exercised under the opt-in profile.
The next implementation milestone is modern VirtIO PCI transport and a basic
2D GPU device, tested against Eve's original driver. Preserve explicit stops
rather than manufacturing CPU values or GPU completion. This does not select
a working ChromeOS compositor or establish an installed Eve boot.

## Original driver and userspace audit

The original kernel source at revision `ca5ac6161115` provides a concrete
non-VirGL path:

* [virtgpu_kms.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/virtio/virtgpu_kms.c)
  conditionally enables VirGL, requests two queues (control and cursor),
  rejects zero scanouts, and requests display information. Capset and EDID
  requests are conditional. Decoded source SHA-256:
  `fba1ad3c0656ed11ee2fe1e8db1faa31b6be8393c933f9b0dc830fbf2df89b02`.
* [virtgpu_drv.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/virtio/virtgpu_drv.c)
  lists optional graphics features and provides dumb-buffer operations.
  Decoded source SHA-256:
  `7abb2eb286faae16ba44a639c2d5eac3f1c51516c6c3229339d3dd8a2d1c77a2`.

The retained [userspace inventory](eve-graphics-userspace.json) records
read-only inspection of the hash-verified original ROOT-A. ELF metadata was
read using `llvm-readelf --dynamic --dyn-syms` on temporary extracted copies;
directory listings and string markers are packaging evidence only.

The only file in `/usr/lib64/dri` is `iris_dri.so`, whose defined DRI driver
export is `__driDriverGetExtensions_iris`. Minigbm contains VirtIO-related
strings, and Chrome's GLES library contains SwiftShader-related strings.
Neither observation demonstrates successful rendering. The packaged
`libvirglrenderer` is not proof of a guest Mesa VirGL driver. Frecon links
libdrm, but its ability to display through this proposed device remains untested.

Start with correctly negotiated 2D features, real resource/backing transfers,
scanout and flush, both queues, fencing and interrupts. The EDID feature is now
implemented as a deterministic virtual-output contract and has an original
guest integration trace. Do not advertise VirGL, blob resources, UUID or context
initialization before implementing their contracts. The first guest acceptance gate is original-driver binding,
DRM device creation and visible frecon output. ChromeOS compositor rendering
and graphical login are separate later gates.

This audit changes no virtual device or guest software. No new guest graphics
test or full Windows regression run accompanied it; the passing suite at
`89a26b9` remains the latest runtime validation. Neither Gumboz's STRAP0 nor
its ASF01 explicit stop is changed.

## Reproduction

Implementation follow-up: the [direct split-queue component](virtio-split-queue.md)
now provides validated scatter/gather requests, response DMA and used-ring
publication with notification suppression. It is not yet attached through PCI
and is not evidence of original-driver graphics initialization.

The [common configuration component](virtio-common-config.md) adds feature/status
negotiation, two-queue lifecycle, reset, and INTx cause/acknowledgement state.
PCI attachment, actual interrupt routing, GPU commands and scanout remain next.

The subsequent [PCI discovery probe](virtio-pci-discovery.md) now attaches under
WHP. Original Eve recovery discovers the PCI function and its built-in
`virtio-pci` driver reaches ACKNOWLEDGE. The modular GPU driver, ACPI interrupt
route and all GPU commands remain incomplete; frecon is still headless.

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
