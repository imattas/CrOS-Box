# Downloaded-board graphics inventory

This is a read-only scan of 14 original Google recovery images available in the
workspace. It is a first batch from the 144-board recovery catalog, not a scan of
every catalog entry and not a compatibility claim. The original images were
opened read-only; no guest files were changed.

`modules.builtin` is Linux's generated list of drivers built into that image's
kernel. A `.ko` file outside that list is a module available from ROOT-A after
the root filesystem is mounted. DRI entries are userspace renderer libraries
found in ROOT-A. An empty DRI cell means this scan found no matching DRI shared
object in the searched paths; it does not prove that no alternate renderer can
exist elsewhere in the image.

| Board | Recovery build | Built-in GPU drivers | ROOT-A GPU modules | ROOT-A DRI renderers | Guest evidence |
| --- | --- | --- | --- | --- | --- |
| Atlas | 16765.38.0 beta | i915, UDL | EVDI | none found | No guest boot |
| Ambassador | 16295.54.71 stable | i915, UDL | EVDI | none found; Intel Vulkan ICD present | KERN-A lacks `dm=` and `root_hexdigest`; no direct boot attempted |
| Link | 10895.78.0 stable | i915, UDL | Cirrus, EVDI, TTM | i965 | Original kernel has not discovered CrOS-Box AHCI disk; original AP firmware structure inventoried, not executed |
| Eve | 15886.44.0 stable | i915, UDL | Cirrus, EVDI, TTM, VirtIO GPU | Iris | Diagnostic VirtIO DRM/scanout/input work; normal init reaches verified ROOT-B but enters STATE self-repair before VirtIO DRM initialization |
| Zork | 16805.36.0 stable | AMDGPU, UDL | EVDI | RadeonSI | Original installed OS reaches serial login; GPU profile is blocked |
| Hatch | 16836.33.0 stable | i915, UDL | EVDI | none found | Guest i915 stops at the documented DFSM boundary |
| Brya | 16836.32.0 stable | i915, UDL | EVDI | none found | No guest boot |
| Volteer | 16836.33.0 stable | EVDI, i915, UDL | none found | none found | No guest boot |
| Dedede | 16868.24.0 stable | i915, UDL | EVDI | none found | No guest boot |
| Nissa | 16868.24.0 stable | i915, UDL | EVDI | none found | No guest boot |
| Octopus | 16868.24.0 stable | i915, UDL | EVDI | none found | No guest boot |
| Grunt | 16883.10.0 beta | AMDGPU, UDL | EVDI | RadeonSI | No successful guest GPU initialization |
| Nami | 16267.66.0 stable | i915, UDL | Cirrus, EVDI, TTM, VirtIO GPU | none found; Intel Vulkan ICD present | KERN-A lacks `dm=` and `root_hexdigest`; no direct boot attempted |
| Reven | 16868.24.0 stable | VirtIO GPU, EVDI, UDL | AMDGPU, i915, Nouveau, Radeon and helpers | VirtIO, Iris, Crocus, RadeonSI, Nouveau, software renderers | Original kernel initializes VirtIO DRM; frecon selects it; developer-mode wipe requests a real reboot; no graphical login |

Reven was the strongest packaging match in this batch and the first new guest
integration target. In the unchanged-image run, its own built-in VirtIO driver
initialized and ChromeOS `frecon` selected the resulting DRM card. Its own ROOT-A
also contains `virtio_gpu_dri.so` and Chrome's GBM/DRM dependencies. This is real
driver and frecon integration, but not a graphical-login result. Reven is
ChromeOS Flex and remains a separate profile; do not combine its userspace with
another board. See [the run record](reven-guest-integration.md).

All 14 embedded initramfs CPIO scans completed and found no GPU module or GPU
firmware entries. This makes the in-kernel built-in entries especially useful
for early DRM investigation, while loadable modules require later ROOT-A
availability. These scans do not establish successful device discovery,
`/dev/dri`, renderer selection, scanout, or a desktop.

The Ambassador and Nami KERN-A signed command lines contain `root=/dev/dm-0`
but no inline `dm=` table or `root_hexdigest`. The firmware-supplied root
mapping is therefore unknown in this direct-loader setup. We did not invent a
verity table to force either recovery image to boot; both remain static-only
board profiles.

## Firmware package metadata

The updater bundles in all 14 downloaded ROOT-A images were scanned read-only.
The public [ChromiumOS firmware updater documentation](https://chromium.googlesource.com/chromiumos/platform/firmware/+/refs/heads/main/README.md)
describes the updater's embedded manifest and firmware package format. This
inventory reads `manifest.json` directly from the archive in memory; it does
not run the updater. It hashes the updater and each manifest-referenced AP/EC
payload, and records profile names, versions, sizes, and keyset paths. No
firmware payload was written to disk, executed, or committed.

| Board image | Inventory result | Profiles | Notes |
| --- | --- | ---: | --- |
| Link | Complete legacy GNU shar | 1 | Static AP/EC IDs parsed; their `VERSION.md5` checks matched. |
| Eve | Complete | 1 | Manifest parsed. |
| Zork | Complete | 17 | Manifest parsed. |
| Hatch | Complete | 12 | Manifest parsed. |
| Ambassador | Complete | 6 | Includes Ambassador, ASUS, CTL, Genesis, Moonbuggy, and Scout profiles. |
| Atlas | Complete | 1 | Manifest parsed. |
| Brya | Complete | 32 | Manifest parsed. |
| Volteer | Complete | 15 | Manifest parsed. |
| Dedede | Complete | 107 | Manifest parsed. |
| Nissa | Complete | 255 | Manifest parsed. |
| Octopus | Complete | 93 | Manifest parsed. |
| Grunt | Complete | 11 | Manifest parsed. |
| Nami | Complete | 9 | Multiple Nami-family profiles and firmware revisions. |
| Reven | Updater absent | 0 parsed | No `/usr/sbin/chromeos-firmwareupdate` in ROOT-A. |

The scan parsed 12 ZIP manifests, with 559 profile records, plus Link's one
legacy profile. Profiles are device/update configurations, not a one-to-one
list of board codenames. The machine report is reproducible at ignored
`logs/all-board-firmware-inventory.json` and contains hashes for the exact
packages without storing those packages again. The scanner and its tests are
included in this change; rerun it against newly downloaded recovery images to
extend coverage.

| Board | Firmware updater SHA-256 | AP/EC payload entries | Matching entries |
| --- | --- | ---: | --- |
| Link | `021a2f1bbb7d67fa01e04d32e55e31eb8e0e24def0a787b6701407e8c62633c7` | 2 | Google_Link AP BIOS and EC |
| Ambassador | `33c311d7e9cc52f4abc002e817365ab00769c1b28eb7afcfc0b2b1cfbf4cc9ae` | 8 | BIOS/EC pairs for ambassador, moonbuggy, scout, and genesis |
| Nami | `59fe2615965c35d3bf9af02619920cd70a4f2d81b0768a7655531caa4124b457` | 14 | Multiple Nami BIOS/EC revisions, including 10775-175-0, 10775-145-0, 10775-123-0, 10775-108, and 10775-19 |

For Link, the shell wrapper and `VERSION` text identify platform
`Google_Link`, AP `Google_Link.2695.1.169` for RO and RW, and EC
`link_v1.2.145-352afa8`. The AP image is 8 MiB (SHA-256
`3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90`); the EC
image is 260,096 bytes (SHA-256
`0fea2ea546fefcb00ff5ee016ece09da8861a16086c3da7371dc50928d4c435a`). Their
internal `VERSION.md5` entries matched the in-memory payload hashes. The
[public firmware refs](https://chromium.googlesource.com/chromiumos/platform/firmware/+refs)
include `firmware-link-2695.B`; the recovery bundle's version identifies the
matching `2695.1.169` build. This establishes firmware identity and bytes, not
that CrOS-Box can execute the firmware.

The same Link AP was structurally scanned in memory using the pinned vboot
[FMAP parser/header](../downloads/vboot-r154/host/lib/fmap.c) and coreboot
[CBFS serialized definitions](../downloads/pinned-cbfs_serialized.h). Its FMAP is version 1.0 at `0x610000`,
with a declared 8 MiB image and 30 areas. The `BOOT_STUB` area (`0x700000`,
1 MiB) contains `fallback/romstage`, `fallback/coreboot_ram`, and
`fallback/payload`. The ramstage is LZMA-compressed, has an entry/load address
of `0x100000`, 81,842 stored code bytes, and a 368,640-byte memory image. The
payload is CBFS type `0x20`; its contents have not been decoded or identified.
These names and headers establish the original firmware's stage/payload layout,
not stage selection, signature checks, execution, or a firmware-to-kernel boot.
`FW_MAIN_A/B` and their verified-boot contents remain unexamined.

For the selected `ambassador` manifest profile, AP firmware is
`Google_Ambassador.13324.283.0` (RO) / `Google_Ambassador.13324.967.0` (RW).
The public firmware build helper says Ambassador uses the Puff package set;
the [public firmware refs](https://chromium.googlesource.com/chromiumos/platform/firmware/+refs)
include `firmware-puff-13324.B`. For the profile named `nami`, AP firmware is
`Google_Nami.10775.19.0` for both RO and RW; the bundle also includes distinct
Nami-family profiles such as Akali, Bard, Ekko, Pantheon, and Sona. Public
firmware refs include [Nami 10775 branches](https://chromium.googlesource.com/chromiumos/platform/firmware/+refs).
Do not choose a subprofile without matching the recovery/device identity.

These are recovery-image-provided update candidates, not extracted boot ROMs
validated for virtual execution. The next firmware step is mapping each selected
device identity to the firmware branch/build configuration and documenting its
boot-stage interfaces. The updater packaging source says the board firmware
package can depend on `chromeos-bootimage` and `chromeos-ec`; the public
[firmware build helper](https://chromium.googlesource.com/chromiumos/platform/dev-util/+/HEAD/contrib/update_program_fw)
also records Ambassador's shared Puff package set. Keep each board's firmware
package separate from the GPU and CPU profile.

## Image hashes

SHA-256 hashes below identify the exact raw recovery images used above. Atlas is
a beta image; the other listed images are the builds named in the table.

| Board | Recovery image SHA-256 |
| --- | --- |
| Atlas | `2cd02ebbfb1588d786684448cd34e6b0ca34cac6719a20b1c9cf9651985becdb` |
| Ambassador | `854ee040025ab0cf15c9ac24907ca6a9ad05ba73b235681f10de672acb4172c8` |
| Link | `577740062673923b63e03558171863ef8c17ea4194dd69f835a54126c8f48571` |
| Eve | `3931aa759548795818b08498946c16e5467be21ca98b83d4c3104beb15c8bb78` |
| Zork | `08fd74a0f6a096f1aea8d488efd023b51335afd59b22bf3931aeaeef17878968` |
| Hatch | `c7e35c901f70eee78ac5b05e8c2ab5238ad39d41d70a8524577dc21f285f3952` |
| Brya | `45268d820dfdb023ef8c68665c80ecdc4e09a200ed6e376f7344a6f74143f143` |
| Volteer | `ae829853114d74aea10ba1b2c4d3ba986de9d86ae6f1642ff9298cb40b559116` |
| Dedede | `5ed1264b209a658cdb262a752a4955fa307f50e3a9ee668084b3b9b6a2837332` |
| Nissa | `ed53ab3af8ab30aff10a124df43eb101f8712e6fc54cd540de3619f8d151e468` |
| Octopus | `0b52a88604751f21af3940218a7ffe3aec150698b017e284d91e5456fa986d59` |
| Grunt | `c2d4b2792488300cec8ebcc7f9ab19bed26103fb11c7d59dc61cac190f9940af` |
| Nami | `2cf322255c21e4dbb746c93a375ec7f1af9c2407d00eefae13a09e68f9993d72` |
| Reven | `b31810e98679bb2b3e08bad2fa79477d6e29167f12e9a29823189f7734110673` |

## Reproduction

Create `.venv-tools` using the steps in [platform evidence](platform-evidence.md),
then scan the original recovery `.bin` files:

```powershell
$images = Get-ChildItem images -Recurse -File |
  Where-Object { $_.Name -like 'chromeos_*_recovery*' -and $_.Extension -eq '.bin' } |
  ForEach-Object { $_.FullName }
.venv-tools/Scripts/python.exe tools/inventory_online_graphics.py @images `
  --output logs/all-downloaded-graphics-inventory.json
.venv-tools/Scripts/python.exe tools/inventory_online_initramfs.py @images `
  --output logs/all-downloaded-initramfs-inventory.json
.venv-tools/Scripts/python.exe tools/inventory_recovery_firmware.py @images `
  --output logs/all-board-firmware-inventory.json
```

The reports stay in ignored `logs/`; the images stay in ignored `images/`.
The scripts retrieve no files and do not alter the images.
