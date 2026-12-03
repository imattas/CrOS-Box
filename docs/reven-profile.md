# Reven / ChromeOS Flex recovery profile

This is a read-only inventory of the original Google Reven recovery image. It
is a separate profile from Octopus. The external `dinnerVM` project combines an
Octopus recovery image with drivers from Reven and patches guest packages; that
cross-image build is not evidence about either original image's behavior.

## Image and kernel identity

The guest-tested image is the stable Reven recovery image:
`chromeos_16868.24.0_reven_recovery_stable-channel_RevenMPKeys-v11.bin.zip`.
The recovery catalog now lists the newer stable release 16868.29.0. Its image
and partitions have been scanned read-only, but the guest integration results
below remain specific to 16868.24.0. See the
[all-board graphics scan](all-board-graphics-scan.md#reven--virtio-gpu) for the
newer image hashes and scan results.
The image is labeled ChromeOS Flex and reports Linux
`6.12.100-01499-gc4171a445c06`.

| Artifact | SHA-256 |
| --- | --- |
| Recovery ZIP | `3550a4bdbb71afa33cac6135974517adc3e36e413f389cb410de930dfe055cce` |
| Recovery image | `b31810e98679bb2b3e08bad2fa79477d6e29167f12e9a29823189f7734110673` |
| KERN-A | `741a006d09a9df16ad67a670f6749f1d90b9ea74fb56e0bd2ec2454e1eaf5b9d` |
| Extracted kernel | `259073f1014f223966ca9f830e58f2d2adeae0caab4fdeed4e62ca4c40908108` |

The kernel command line includes `cros_efi`, `drm.trace=0x106`, and
`i915.modeset=1`. The compressed kernel payload is Zstandard. Its `.init.data`
contains a small raw CPIO archive with only `dev`, `dev/console`, and `root`;
the archive scan found no early GPU modules or firmware files.

## Graphics packaging evidence

ROOT-A's `modules.builtin` lists `virtio-gpu.ko`, along with `evdi` and `udl`;
these entries indicate built-in drivers, despite the `.ko` suffix. ROOT-A also
contains an `i915.ko` module. The scanner found these Mesa
DRI files in the same Reven ROOT-A:

- `/usr/lib64/dri/virtio_gpu_dri.so`
- `/usr/lib64/dri/iris_dri.so`
- `/usr/lib64/dri/vmwgfx_dri.so`
- `/usr/lib64/dri/swrast_dri.so`

Chrome's bundled `libGLESv2.so` depends on `libgbm.so.1` and `libdrm.so.2`;
ROOT-A contains those libraries and the Mesa EGL/GBM stack. This makes Reven a
stronger stock VirtIO-renderer candidate than the previously scanned Eve
image, which lacks the renderer its Chrome build requests. These are packaging
findings, not evidence that Chrome selects `virtio_gpu_dri.so` or that WHP
renders successfully.

## Guest integration boundary

The unchanged KERN-A and recovery ROOT-A have now booted under WHP with
`--virtio-gpu-2d`. The original kernel initialized `virtio_gpu`, registered
`fb0`, mounted dm-verity ROOT-A, and original `frecon` selected the VirtIO DRM
card. With the Windows presenter enabled, it sent repeated 1024x768 scanout
frames to the host. A separate writable copy allowed STATE to mount read/write,
the guest's `e2fsck -p` reported the clone's filesystem clean, and a subsequent
normal boot mounted STATE read/write. Startup still cannot create
`/var/cache/dlc` on the read-only ROOT-A, and frecon's drm-master relaxation is
blocked by kernel lockdown. Chrome's renderer selection and a login screen
remain unproven. Current SMBIOS/ACPI identity remains the Gumboz development
profile. See the
[guest integration record](reven-guest-integration.md).

The original developer-mode wipe now triggers two genuine guest system resets;
CrOS-Box resets VirtIO GPU state and boots the original kernel three times in
one process. STATE remains read/write, and the third-boot display reports that
local data is cleared. This direct-kernel path explicitly enters Developer
Mode. Normal non-developer boot and Google account sign-in require the separate
board-matched firmware/Verified Boot path. Chrome renderer selection and the
login screen remain unproven. Continue documenting VirtIO display integration
separately from the firmware security claim.

The same read-only scanners found no GPU modules or firmware in the embedded
initramfs CPIO archive. This does not prevent an in-kernel built-in driver from
probing; it does mean there is no early-loadable GPU module in that archive.
See [the downloaded-board graphics inventory](downloaded-board-graphics.md)
for the comparison with the other original images inspected so far.

Reproduce the host-side scans from the unpacked image with:

```powershell
.venv-tools/Scripts/python.exe tools/inventory_online_graphics.py <reven.bin> --output logs/reven-graphics-inventory.json
.venv-tools/Scripts/python.exe tools/inventory_online_initramfs.py <reven.bin> --output logs/reven-initramfs-inventory.json
```

The detailed JSON logs and recovery image remain in ignored local locations.
