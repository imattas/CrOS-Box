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

## Public PCI identity and topology evidence

The authoritative ChromiumOS device table maps Acer CB311-8H/CB311-8HT
(`Santa`) to the `coral` board and Apollo Lake. The pinned Coral coreboot
family device tree at commit
[`950fc8169b25167d713580db5ab503174067f733`](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/950fc8169b25167d713580db5ab503174067f733/src/mainboard/google/reef/variants/coral/devicetree.cb)
identifies Apollo Lake and enables PCI function `00:02.0`. These sources
establish family-level topology, not Santa-specific subsystem IDs or a
readout from the inspected recovery image's physical target.

Intel's public specifications identify graphics device ID `8086:5A85` for
the Celeron N3350 and N3450, and Intel's Apollo Lake specification update
distinguishes Celeron `0x5A85` from Pentium `0x5A84`. Those are conditional
CPU-to-GPU mappings only. The ChromiumOS device table does not state which
CPU SKU the named Santa model or this recovery-image variant uses, so neither
ID is assigned to Santa here. No authoritative Santa PCI subsystem vendor or
device ID was found.

The provenance and promotion gate are recorded in
[`coral-santa-gpu-identity-evidence.json`](coral-santa-gpu-identity-evidence.json).
Run the deterministic read-only validator and its focused tests with:

```powershell
.venv-tools/Scripts/python.exe tools/validate_coral_gpu_identity_evidence.py
.venv-tools/Scripts/python.exe -m unittest tests.test_coral_gpu_identity_evidence -v
```

The validator preserves the distinction between known Coral-family topology
and unresolved product identity. It rejects assigning a conditional ID to
Santa without product-specific evidence and keeps profile eligibility and
guest boot disabled. It records public source URLs but does not fetch them at
test time.

Sources:

* [ChromiumOS Developer Information for ChromeOS Devices](https://www.chromium.org/chromium-os/developer-information-for-chrome-os-devices/) — named Santa model, board, and SoC family.
* [Pinned Coral coreboot device tree](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/950fc8169b25167d713580db5ab503174067f733/src/mainboard/google/reef/variants/coral/devicetree.cb) — Coral-family SoC and enabled PCI function.
* [Intel Celeron N3350 specifications](https://www.intel.com/content/www/us/en/products/sku/95598/intel-celeron-processor-n3350-2m-cache-up-to-2-40-ghz/specifications.html) and [N3450 specifications](https://www.intel.com/content/www/us/en/products/sku/95596/intel-celeron-processor-n3450-2m-cache-up-to-2-20-ghz/specifications.html) — conditional device ID `0x5A85` for those CPU SKUs.
* [Intel Apollo Lake specification update](https://cdrdv2-public.intel.com/615560/615560-002.pdf) — processor graphics device ID table (`0x5A85` Celeron, `0x5A84` Pentium).

## Why no unchanged-guest run was attempted

The Coral image index covers many products. The public sources establish
Santa's board family and a PCI function location, but not which exact CPU and
GPU identity belongs to the inspected Santa product/image variant. The Santa
AP/VBT also does not establish a unique PCI ID. Therefore the audit records
vendor, device, and subsystem IDs as unresolved rather than borrowing an
identity from Eve, Hatch, or another Intel board.

There is no Coral/Santa board profile in `boards/` that establishes the
matching PCI identity and chipset/topology contract. Starting an unchanged
guest would require that missing hardware profile, so no guest run was
attempted. No ChromeOS DRM device, display, Chrome UI, or login is demonstrated
by this work.

## Next evidence gate

Obtain authoritative product-specific evidence mapping the inspected Santa
variant to its exact CPU SKU and PCI vendor/device/subsystem IDs, plus matching
topology details for the selected firmware revision. Then compare that exact
identity against the existing i915 implementation before creating a separate
profile or attempting guest integration. The board-family device tree, a
conditional Intel CPU spec, and the `i965_dri.so` package entry are not enough
to select a GPU identity.
