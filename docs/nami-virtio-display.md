# Nami Beta VirtIO GPU and frecon evidence

## Image and scope

This diagnostic uses Google's Nami Beta recovery image
`chromeos_16883.23.0_nami_recovery_beta-channel_NamiMPKeys-v13.bin` (platform
build 16883.23.0). Its SHA-256 is
`61df07820402f72b49d4186c36b8ee0a9df8f289b09d4115b1b5dccc650ba24e`.
The extracted KERN-B kernel is Linux `5.4.302-23889-g53878e86bcb0`, SHA-256
`019b61871b74cd5246137b2b6ca3cec972e862474beb2d36cda855598a8f6353`.

The test pairs that original kernel with its signed ROOT-A dm-verity data and
keeps the recovery source immutable. It uses the repository's separate
writable diagnostic target, checks the original recovery and KERN-A/KERN-B/
ROOT-A/ROOT-B partition hashes, and confirms zero target NVMe writes. This is
not a complete Nami chipset, firmware, or normal verified-boot profile.

## Package evidence

ROOT-A contains the original `virtio_gpu.ko` at the matching kernel release.
The diagnostic initramfs inventory found no VirtIO GPU module or firmware in
the initramfs. The checked userspace contains `libvirglrenderer.so` and an
Intel Vulkan ICD, but no `virtio_gpu_dri.so`/Mesa DRI driver. Thus the guest
image can load the kernel display driver on demand, but the inventory does not
establish a usable Chrome/virtio Mesa renderer.

## Guest integration results

The test `tests/test_nami_virtio_display.py` has three distinct checks:

1. **Diagnostic module path:** The original KERN-B starts with the diagnostic
   shell, `/sbin/modprobe -v virtio_gpu` loads the unchanged ROOT-A module, and
   the kernel reports `[drm] Initialized virtio_gpu`. Original `frecon` selects
   `virtio_gpu`, takes VT ownership, and a diagnostic text write appears in a
   captured 1024x768 Windows scanout. The screen capture contains non-black
   pixels. This demonstrates kernel DRM/frecon scanout after explicit module
   loading, not automatic startup or Chrome rendering.
2. **Bounded normal-init probe:** The same original KERN-B runs with
   `init=/sbin/init` and no guest-side `modprobe`. It reaches original PID 1,
   enumerates/enables the virtual VirtIO PCI transport, and completes within a
   30-second bounded run without panicking. That trace does not show
   `[drm] Initialized virtio_gpu`; therefore it does not prove that normal
   startup makes the modular driver available before `frecon`.
3. **Stock udev coldplug diagnostic:** A diagnostic shell starts the original
   ROOT-A `udevd` and runs an add trigger on the VirtIO bus device. Sysfs reports
   modalias `virtio:d00000010v00001AF4`, and the stock `modules.alias` resolves
   it to `virtio_gpu`. The trigger returns success, but this isolated udev run
   does not load the module. A following explicit `/sbin/modprobe -v
   virtio_gpu` loads the unchanged module/dependencies and DRM initializes.
   This narrows the autoload problem, but it does not reproduce the full
   ChromeOS Upstart event sequence or establish why normal boot misses the
   coldplug event.

The relevant original ROOT-A metadata was read-only hash-checked from the
verified recovery image:

| File | SHA-256 |
| --- | --- |
| `/etc/init/udev-trigger-early.conf` | `3a14d7df8edf0869a6caaf7c62375a3be55108493122a87788ea85270059563f` |
| `/etc/init/udev-trigger.conf` | `b7d6610b09a0f60315a4b3819c006be7c45aeb43753452ee4e89333c7d7e196d` |
| `/lib/udev/rules.d/80-drivers.rules` | `87198a78651a2f71ced048f26a093a97bc05678cd2f0023ced7948fc49c6c5d8` |
| `modules.alias` | `2ec89167626a3bc542a0e0e696e50a44f2b9912bb86df83e799b13c2f1e69003` |

Validation on 2026-12-04: all three focused tests passed, and the full
`scripts/test-windows.ps1` suite completed with its final success message. The
suite also passed the existing Gumboz and Eve original serial-login paths.
Generated evidence hashes for this run:

| Artifact | SHA-256 |
| --- | --- |
| Bounded normal-init trace | `e0cdab6591bf5340a0dfb6ccc1d980f77a005776b04807d4b6299b8d0ae1167c` |
| Manual module/frecon trace | `95d95c97675047dea4741d37055c33782521c1dbf18166b4c9a14621e9879a9c` |
| Captured 1024x768 scanout | `d07cfc5506542597aa93475bf4661a22594fd30ef8f06698a460f51863301858` |
| Udev coldplug diagnostic trace | `d91f58542c43b152a057093d91df3e00fbb7c1a0d1ce0d266a01fd909b45d79c` |

The log and screenshot files are generated under `logs/` and are not
committed.

## Limits and next step

No ChromeOS graphical login, browser acceleration, account sign-in, input
interaction on a desktop, automatic module loading, or normal `frecon` monitor
detection is claimed. The next practical task is to trace the original Nami
startup/module dependency ordering using only its own initramfs and ROOT-A, then
determine whether an existing unmodified startup mechanism loads `virtio_gpu`
early enough. If it does not, the missing renderer package remains an
independent obstacle. Keep guest files unchanged and preserve explicit
unsupported-device behavior.

## Reproduction

On Windows, run `python tests/test_nami_virtio_display.py` from the repository
root after preparing the writable diagnostic target with the repository's
standard image preparation workflow. The complete compatibility gate is
`powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-windows.ps1`.
