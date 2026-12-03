# All-board embedded initramfs inventory

The read-only scanner inspected the embedded initramfs in KERN-A for all 144
downloaded recovery images. A parseable archive was found in 103. In those 103
archives, the scan found no kernel modules, no GPU modules, and no firmware
files. The other 41 remain unknown: 36 kernel images failed the current Linux
setup-header bounds check, and five did not expose an ELF64 kernel payload to
this parser. A parser failure is not evidence that an archive is absent.

The [metadata-only per-board report](all-board-initramfs-index.json) records
image and kernel hashes, archive status, compression, module/firmware paths,
and parse errors. It includes no image or firmware bytes. Re-run the scan from
the preserved recovery downloads with:

```powershell
$manifest = Get-Content logs/all-board-recovery-downloads.json -Raw | ConvertFrom-Json
$images = @($manifest.completed | ForEach-Object { $_.raw_image_path })
.venv-tools/Scripts/python.exe tools/inventory_online_initramfs.py `
  --output logs/all-board-initramfs-inventory.json @images
```

The scanner now reports per-image extraction failures and continues through
the batch. `tests/test_initramfs_inventory.py` covers that failure-preserving
behavior.

## Effect on early graphics and normal boot

The 103 parseable archives provide no early-loadable GPU module or firmware
file. That leaves built-in kernel drivers as the only GPU path in those
initramfs images, unless firmware is embedded through another kernel mechanism
that this CPIO scan cannot see. ROOT-A's `modules.builtin` and `modules.dep`
are a separate later-stage inventory; a ROOT-A module is not thereby available
before ROOT-A mounts.

Reven's VirtIO GPU is built into its matching kernel and the existing 16868.24.0
guest run reached real VirtIO DRM/frecon scanout. The newer Reven 16868.29.0
archive was found and also contains no module or firmware files, but that newer
image has not been guest-booted. Reven is ChromeOS Flex, so this remains a
research result, not a non-Flex board promotion or account-sign-in result.

This inventory does not prove when `frecon` starts, whether ChromeOS loads a
module from ROOT-A before display ownership, or whether Chrome initializes its
renderer. It also does not advance Verified Boot, normal-mode state, or Google
account sign-in.
