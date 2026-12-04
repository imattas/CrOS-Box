# Nissa Beta 16883.10.0 package audit

This is the original 16883.10.0 scan. A later Nissa recovery is now available
at Beta 16883.23.0; its separate read-only results are in the
[16883.23.0 graphics package audit](nissa-16883.23-beta-audit.md).

This is a read-only package audit of the newest Nissa Beta recovery artifact
listed in the recovery catalog when checked on 2026-12-03. It is an older
platform build than the global Beta 16883.23.0 announcement, and it is not
claimed to be the newest ChromeOS build overall. The recovery ZIP came from
Google's download server:
[`chromeos_16883.10.0_nissa_recovery_beta-channel_NissaMPKeys-v76.bin.zip`](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.10.0_nissa_recovery_beta-channel_NissaMPKeys-v76.bin.zip).
The [Nissa recovery catalog](https://cros.download/recovery/nissa) listed
platform version 16883.10.0, Beta channel, kernel
`6.6.147-09792-gc3031f3e2ec6`.

## Pinned artifacts

| Artifact | SHA-256 |
| --- | --- |
| Recovery ZIP | `03d7584498382e004d645640336772961fd078f4716c44e9e8a655e8c5d6521b` |
| Raw recovery image | `e30eea2f41fe9234ad2a377c0e396ccf330d7dca5e59c31c4cc96d1cb7e90029` |
| KERN-A partition | `6441928f66672388c956ca0174a30cb9f5aaf72299402566fc31ea45b6b5a51e` |
| Extracted kernel | `fe3376f97c2a2320fcf5013819007c6a7121e08fe64058dd24293352f62d5d48` |
| ROOT-A partition | `fb206de85ed8ca1385842c20ae7f5e523db203953ff545206bba08bd7ec0aadf` |

The recovery image is under the ignored `images/all-board-recoveries/nissa/`
directory. Read-only inventories are in ignored `logs/nissa-16883.10.0-graphics.json`
and `logs/nissa-16883.10.0-initramfs.json`.

## Graphics and networking contents

The extracted kernel identifies as `6.6.147-09792-gc3031f3e2ec6`. Its command
line includes `i915.modeset=1` and `i915.enable_guc=3`. ROOT-A's matching
`modules.builtin` lists `kernel/drivers/gpu/drm/i915/i915.ko`, so i915 is
available as a built-in driver for this image. The embedded early archive has
4,929 entries but no GPU modules or GPU firmware paths. This is not an obstacle
to built-in i915 itself, but does not establish that the board's required
firmware is available at the needed point in boot.

ROOT-A includes `/usr/lib64/libvulkan_intel.so` and Chrome's EGL/GLES libraries,
but the scan found no `dri/*_dri.so` Mesa driver such as `iris_dri.so`. The
presence of `libvulkan_intel.so` alone does not prove Chrome can create a
renderer on the modeled GPU. The module inventory found no packaged e1000,
VirtIO-net, or other recognized network driver in either `modules.builtin` or
`modules.dep`.

These findings support a separate Nissa/i915 investigation, but do not yet
justify guest boot. The exact Nissa CPU identity, GPU PCI identity, GT topology,
firmware requirements, and matching renderer contract have not been established
in CrOS-Box. Do not reuse the Gumboz, KBL, CML, or Nautilus device profile for
Nissa based on this package scan alone. No original guest boot, i915 bind, DRM
device, frecon scanout, network interface, or graphical login was tested.

## Reproduction

```powershell
.venv-tools/Scripts/python.exe tools/inventory_online_graphics.py `
  images/all-board-recoveries/nissa/chromeos_16883.10.0_nissa_recovery_beta-channel_NissaMPKeys-v76.bin `
  --output logs/nissa-16883.10.0-graphics.json
.venv-tools/Scripts/python.exe tools/inventory_online_initramfs.py `
  images/all-board-recoveries/nissa/chromeos_16883.10.0_nissa_recovery_beta-channel_NissaMPKeys-v76.bin `
  --output logs/nissa-16883.10.0-initramfs.json
```

At the time of this audit (2026-12-03), Nissa's newest cataloged Beta artifact
was 16883.10.0. The later 16883.23.0 image and subsequent Dev-channel
availability check are recorded in the
[separate 16883.23.0 audit](nissa-16883.23-beta-audit.md); this file remains
specific to the older image and its original scan.
