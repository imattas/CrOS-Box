# Coral / Santa i915 candidate audit

## Scope

This is a read-only inspection of the official Coral Stable recovery image
`15886.44.0`. It validates the original image and the KERN-A/ROOT-A contents
against `docs/all-board-graphics-index.json`. It does not boot the guest,
execute firmware, or claim DRM, scanout, or login support.

Reproduce from the repository root on Windows:

```powershell
.venv-tools/Scripts/python.exe tools/audit_i915_candidate.py `
  --board coral `
  --image images/chromeos_15886.44.0_coral_recovery_stable-channel_mp-v23.bin
.venv-tools/Scripts/python.exe -m unittest tests.test_i915_candidate_audit -v
```

The inspector opens the recovery image read-only, checks both GPT copies, and
hashes the image and relevant partitions. It never extracts or rewrites guest
files. The test requires the preserved original image and Santa AP artifact;
missing artifacts fail the test.

## Verified image contents

| Artifact | Result |
| --- | --- |
| Recovery image | `15886.44.0`, 2,331,324,928 bytes; SHA-256 `1749edc904b35140071ef0c7a86559dadc726c12caa9f7c15eaaccfb513f5fc1` |
| KERN-A partition | SHA-256 `60f4f0f9c5ca84a55391604c7ee3a980c0c7f7ccc8805f5f828f445e2d823f4d` |
| Extracted kernel | Linux `5.10.216-24917-gf16c23f03eb6`; SHA-256 `0e3980995f715556c3d0f3a977a1f09446a404c96b55f8328168b174965b0b1c` |
| ROOT-A partition | SHA-256 `3b686b650327f7d62d49abe1d7656e884662fc26b8b86741bdec6abf011d6569` |
| Kernel command line | Includes `init=/sbin/init`, `root=/dev/dm-0`, `i915.modeset=1`, and `drm.trace=0x106` |
| Full kernel `.config` | Not packaged at the checked ROOT-A config paths; no embedded `IKCFG_ST` marker was found |
| Built-in driver metadata | ROOT-A `modules.builtin` lists `kernel/drivers/gpu/drm/i915/i915.ko`; this is build metadata, not a recovered full `.config` |
| Embedded initramfs | 1,435 entries; no separate GPU modules or firmware paths found |
| ROOT-A renderer | `/usr/lib64/dri/i965_dri.so`, 12,228,040 bytes; SHA-256 `c4e24cacfa99be47a63b2da11252a91e6ab9cf628b46029a008f09da8e64e4e0` |

ROOT-A also contains BXT-named i915 firmware files `bxt_dmc_ver1_07.bin`
and `bxt_guc_62.0.0.bin`. The `modules.builtin.modinfo` metadata lists
`bxt_huc_2.0.0.bin`, but that file was not found at the corresponding ROOT-A
path. These are package observations only: the metadata covers supported
driver firmware names and does not establish which files a particular GPU
requires.

The separate Santa updater AP is present at
`images/recovery-firmware/coral-stable/santa/ap.bin`, SHA-256
`be7a21f9ad0e788726662abffb79436024f4bb9f0c5c0d1409eb0ce3ed3c6af5`. The
existing [Santa VBT audit](santa-vbt-evidence.md) validates its VBT against the
pinned i915 parser. That AP/VBT is separate evidence; it was not executed or
attached to this recovery-image inspection.

## Why no unchanged-guest run was attempted

The Coral image index covers many products. It does not identify which
physical GPU PCI device belongs to the Santa product. The Santa AP/VBT also
does not establish a unique PCI ID. Therefore the audit records vendor and
device IDs as unresolved rather than borrowing an identity from Eve, Hatch, or
another Intel board.

There is no Coral/Santa board profile in `boards/` that establishes the
matching PCI identity and chipset/topology contract. Starting an unchanged
guest would require that missing hardware profile, so no guest run was
attempted. No ChromeOS DRM device, display, Chrome UI, or login is demonstrated
by this work.

## Next evidence gate

Obtain a board-specific, source-backed mapping from a named Coral product and
matching firmware revision to its i915 PCI vendor/device/subsystem IDs and
relevant platform topology. Then compare that exact identity against the
existing i915 implementation before creating a separate profile or attempting
guest integration. The `i965_dri.so` package entry alone is not enough to
select a GPU identity.
