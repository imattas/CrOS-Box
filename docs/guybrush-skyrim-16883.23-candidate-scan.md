# Guybrush and Skyrim Beta 16883.23 graphics candidates

Read-only scans of the official Google Beta 16883.23.0 recovery images found
two additional AMD graphics candidates. Neither image was booted, and no guest
partition or file was modified. These are static package results, not board
compatibility or GPU-initialization evidence.

| Board | Recovery ZIP SHA-256 | Raw recovery SHA-256 | KERN-A SHA-256 | ROOT-A SHA-256 | Kernel SHA-256 |
| --- | --- | --- | --- | --- | --- |
| Guybrush | `68360a2d53e534533dfed6fc3d4b6b41828adc9778fc9e5e5974e3b8604450cb` | `f0c9ea2cb8f3ff753b26ad4411ee840078d9c976e902e29bac827b1d9ed05242` | `ed01bd9524f755438275db1628359b8b16eb402ffb510825cd0d57e59d04dc20` | `882187ebd297e45abb23c3cc105e3bbd89e3142e2f60c8380eb4920468ee76ea` | `d54051536de5f4e11a20e59d77d3d3b8588f6b60fed89f01a6477721550e2079` |
| Skyrim | `03911b2715d7894bd81c6d64de4c53e3fb841e9388a02e0e7fb7244bb83d8baf` | `c06bf44e77139f11d54cec7990dc2851dcd16590071d49c728da3bac297f4052` | `20636226a543146d744b534b43cabdde379ec22c3337442c5cfb3532a1d16b14` | `481b7fc1cca0a7dafe5c90b670ee0bb8cf946556b247cf64cc28499087163ac0` | `f943f833e7856107daa245f07d98bdefe07a012db9e43afce90f32b0cee7417a` |

Both kernel releases are `6.6.147-09792-gc3031f3e2ec6`. The original
`modules.builtin` metadata lists AMDGPU and UDL, while EVDI is modular. ROOT-A
contains RadeonSI (`radeonsi_dri.so`), Mesa EGL/GLES/GBM, Chrome ANGLE and
Vulkan Radeon libraries. The initramfs scans found no GPU module or GPU
firmware payload (4,827 Guybrush entries; 4,831 Skyrim entries).

Current public ChromiumOS overlay profiles map Guybrush to `chipset-cezanne`
and Skyrim to `chipset-mendocino`. Those chipset profiles request built-in
AMDGPU firmware bundles: Renoir + Green Sardine for Cezanne, Yellow Carp +
GC 10.3.7 for Mendocino. ChromiumOS's kernel eclass documents that
`builtin_fw_*` selections are compiled into the kernel through
`CONFIG_EXTRA_FIRMWARE`. This is useful build-profile evidence, but the current
overlay head is not pinned to the 16883.23 release build, and that image's
kernel config could not be extracted. We therefore have not verified which
firmware bytes, if any, are embedded in these exact recovery kernels.

The package scan's 525 generic AMDGPU firmware requirement strings and zero
exact ROOT-A matches are not ASIC-scoped and do not establish that required
firmware is missing; the intended build may embed it in the kernel. The public
device/overlay metadata identifies the platform families, but does not establish
the exact PCI vendor/device/subsystem/revision that the 16883.23 kernel exposes.
The built-in driver observation is based on packaged module metadata, not a
recovered `CONFIG_DRM_AMDGPU` setting. The full logs are under
`logs/guybrush-16883.23-current-*`, `logs/skyrim-16883.23-current-*`, and
`logs/guybrush-skyrim-current-*`.

Next gate: pin the release-matched board overlay/kernel config or inspect the
kernel's embedded firmware table, then establish the board GPU PCI identity
from applicable release metadata. Only then configure an original-kernel GPU
probe and preserve its first unsupported MMIO access. No `/dev/dri`, frecon,
login, or Google account result is established by this inventory.

Public source references: [Guybrush profile parent](https://chromium.googlesource.com/chromiumos/overlays/board-overlays/+/HEAD/overlay-guybrush/profiles/base/parent), [Skyrim profile parent](https://chromium.googlesource.com/chromiumos/overlays/board-overlays/+/HEAD/overlay-skyrim/profiles/base/parent), [Cezanne chipset profile](https://chromium.googlesource.com/chromiumos/overlays/board-overlays/+/HEAD/chipset-cezanne/profiles/base/make.defaults), [Mendocino chipset profile](https://chromium.googlesource.com/chromiumos/overlays/board-overlays/+/HEAD/chipset-mendocino/profiles/base/make.defaults), and the [ChromiumOS kernel eclass firmware configuration](https://chromium.googlesource.com/chromiumos/overlays/chromiumos-overlay/+/HEAD/eclass/cros-kernel.eclass).

The images were downloaded from Google's recovery server:

* [Guybrush Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_guybrush_recovery_beta-channel_GuybrushMPKeys-v12.bin.zip)
* [Skyrim Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_skyrim_recovery_beta-channel_SkyrimMPKeys-v13.bin.zip)
