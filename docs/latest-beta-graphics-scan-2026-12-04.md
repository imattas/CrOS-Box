# Latest Beta graphics package scan (2026-12-04)

Read-only inspection of the official Google ChromeOS Beta 16883.23.0 recovery
images for Coral, Nissa, and Volteer. The images were downloaded from the
Google recovery URLs below, SHA-256 hashed, and inspected by board partition.
No guest was booted and no files were copied between images.

| Board | Recovery ZIP SHA-256 | Raw image SHA-256 | KERN-A SHA-256 | ROOT-A SHA-256 | Kernel release |
| --- | --- | --- | --- | --- | --- |
| Coral | `975cf3180df5738297622e3dd4384a3918334ec31d261e9b8c711613d4bf3fe3` | `3cc537e9288513d5c74e0884b36123ea79f15ba7275543624796022130fd0fcc` | `8bc65dbf072320e7fa0f5059c8659dad8ed85499f0c5479ee5cfd2859bf5f25d` | `0320b1d5a3d7d7f3818a9e94b010dd62db5c89f98de0f3dcdf77f479d9c4b0a7` | `5.10.262-26501-g1588f1800042` |
| Nissa | `acf139875e6f934536207940724879f7b1606132e9d9f0afcaeed5533f89fe57` | `79564ef321c3171b358cd0d942465ddf04c73f649b0a001d5454f519b00057af` | `e86aa6697db9d6ae60779b8e7eca171ad2c9c4ebf3b80c6ec6e7e30f8fad07c3` | `a2e651e33d1cf4cf45c3d0b8424f2105b1a8919418aa2a17efd26e29defb8095` | `6.6.147-09792-gc3031f3e2ec6` |
| Volteer | `c761aa818ab055dbe28eee7b753a854c0f50a2f363926b3d14895060e6fe1ffc` | `346cf3c76541feba3d0995c45427bced928aa21da23971ad6254dd03ba3579eb` | `bb9b5a6c23ddf48a2b16666f697fbb01153012af2d05d9505d74b5140cf5d0eb` | `a69aaba940110b22cfedb819efcb912ff6dee2a342ee63cfb3276cf912135b97` | `6.12.100-01501-g51b95a8c6ae3` |

The ZIPs are Google-hosted recovery images:

- [Coral Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_coral_recovery_beta-channel_CoralMPKeys-v28.bin.zip)
- [Nissa Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_nissa_recovery_beta-channel_NissaMPKeys-v76.bin.zip)
- [Volteer Beta 16883.23.0](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_volteer_recovery_beta-channel_VolteerMPKeys-v15.bin.zip)

## Findings

All three kernels list i915 and UDL as built-in. Coral and Nissa also have
`evdi` as a ROOT-A module; Volteer lists EVDI as built-in. The embedded
initramfs scans found no GPU modules or GPU firmware: Coral had 1,433 entries,
Nissa 4,929, and Volteer 4,837. This does not prove every possible firmware
loading path is absent, but there is no initramfs i915 module/firmware path in
these images.

None of the three ROOT-A filesystems contains a standalone Mesa DRI driver
library. Nissa and Volteer include Intel Vulkan libraries and
`libvirglrenderer`; Coral includes Chrome EGL/GLES, minigbm, and
`libvirglrenderer`. Those packages do not by themselves establish a matching
DRI renderer usable by ChromeOS' original login stack. The scans did not find
a VirtIO GPU kernel driver in these ROOT-A images.

Therefore none changes the current board ranking for an unchanged-guest
graphical-login attempt. The images are newer package evidence, not evidence
of guest GPU initialization, `/dev/dri`, frecon monitor detection, or login.
See also [Nissa's earlier Beta audit](nissa-16883.23-beta-audit.md) and the
[all-board recovery coverage register](all-board-coverage.md).
