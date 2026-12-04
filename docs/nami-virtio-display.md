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

The test `tests/test_nami_virtio_display.py` has two distinct checks:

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

Validation on 2026-12-04: both focused tests passed, and the full
`scripts/test-windows.ps1` suite completed with its final success message. The
suite also passed the existing Gumboz and Eve original serial-login paths.
Generated evidence hashes for this run:

| Artifact | SHA-256 |
| --- | --- |
| Bounded normal-init trace | `185e2eb807859bbbcfbec5ab3fbc7e529c4fd1baa90cca1c7628f930e1dd0244` |
| Manual module/frecon trace | `b39735a2a629caa2127e8adbf989c0587b8d3a02a1e58ea6e44a7eccf51deddb` |
| Captured 1024x768 scanout | `d07cfc5506542597aa93475bf4661a22594fd30ef8f06698a460f51863301858` |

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
