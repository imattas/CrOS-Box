# Downloaded-board graphics inventory

This is a read-only scan of 20 original Google recovery images across 18 board
families available in the workspace. It is a first batch from the 144-board
recovery catalog, not a scan of every catalog entry and not a compatibility
claim. The original images were opened read-only; no guest files were changed.

`modules.builtin` is Linux's generated list of drivers built into that image's
kernel. A `.ko` file outside that list is a module available from ROOT-A after
the root filesystem is mounted. DRI entries are userspace renderer libraries
found in ROOT-A. An empty DRI cell means this scan found no matching DRI shared
object in the searched paths; it does not prove that no alternate renderer can
exist elsewhere in the image.

| Board | Recovery build | Built-in GPU drivers | ROOT-A GPU modules | ROOT-A DRI renderers | Guest evidence |
| --- | --- | --- | --- | --- | --- |
| Atlas | 16765.38.0 beta | i915, UDL | EVDI | none found | No guest boot |
| Ambassador | 16295.54.71 stable | i915, UDL | EVDI | none found; Intel Vulkan ICD present | KERN-A lacks inline `dm=`; official recovery obtains the table from KERN-B; no guest boot |
| Link | 10895.78.0 stable | i915, UDL | Cirrus, EVDI, TTM | i965 | Recovery KERN-A signature verified with Link AP recovery key; original kernel has not discovered CrOS-Box AHCI disk; firmware not executed |
| Eve | 15886.44.0 stable | i915, UDL | Cirrus, EVDI, TTM, VirtIO GPU | Iris | Recovery KERN-A signature verified with Eve AP recovery key; diagnostic VirtIO DRM/scanout/input work; normal init reaches verified ROOT-B but enters STATE self-repair before VirtIO DRM initialization |
| Zork | 16805.36.0 stable | AMDGPU, UDL | EVDI | RadeonSI | Recovery KERN-A signature verified with Gumboz AP recovery key; original installed OS reaches serial login; GPU profile is blocked |
| Hatch | 16836.33.0 stable | i915, UDL | EVDI | none found | Recovery KERN-A signature verified with Hatch AP recovery key; guest i915 stops at the documented DFSM boundary |
| Brya | 16836.32.0 stable | i915, UDL | EVDI | none found | Recovery KERN-A signature verified with Brya AP recovery key; no guest boot |
| Volteer | 16836.33.0 stable | EVDI, i915, UDL | none found | none found | No guest boot |
| Dedede | 16868.24.0 stable | i915, UDL | EVDI | none found | No guest boot |
| Coral / Santa | 15886.44.0 stable | i915, UDL | EVDI | i965 | KERN-A verifies under the `santa` AP recovery key; KERN-B/ROOT-A binding audit passes; no guest boot |
| Soraka | 16463.45.0 beta | i915, UDL | EVDI | Intel Vulkan ICD; no standalone DRI renderer found | Static candidate only; Kaby Lake-Y profile, no guest boot |
| Brask | 16883.10.0 beta | i915, UDL | EVDI | Intel Vulkan ICD; no standalone DRI renderer found | Recovery KERN-A signature verified with Brask AP recovery key; no standalone DRI renderer or guest boot |
| Rammus | 16883.10.0 beta | i915, UDL | EVDI | Intel Vulkan ICD; no standalone DRI renderer found | Recovery KERN-A signature verified under `leona` AP GBB recovery key; no firmware execution or guest boot |
| Nissa | 16883.23.0 beta | i915, UDL | EVDI | Intel Vulkan ICD; no Mesa DRI renderer found | Newest downloadable Beta scanned; no guest boot; [package audit](nissa-16883.23-beta-audit.md) |
| Octopus | 16868.24.0 stable | i915, UDL | EVDI | none found | No guest boot |
| Grunt | 16883.10.0 beta | AMDGPU, UDL | EVDI | RadeonSI | Recovery KERN-A signature verified with Grunt AP recovery key; no successful guest GPU initialization |
| Nami | 16267.66.0 stable | i915, UDL | Cirrus, EVDI, TTM, VirtIO GPU | none found; Intel Vulkan ICD present | KERN-A lacks inline `dm=`; official recovery obtains the table from KERN-B; no guest boot |
| Reven | 16868.24.0 stable | VirtIO GPU, EVDI, UDL | AMDGPU, i915, Nouveau, Radeon and helpers | VirtIO, Iris, Crocus, RadeonSI, Nouveau, software renderers | Original kernel initializes VirtIO DRM; frecon selects it; developer-mode wipe requests a real reboot; no graphical login |

Reven was the strongest packaging match in this batch and the first new guest
integration target. In the unchanged-image run, its own built-in VirtIO driver
initialized and ChromeOS `frecon` selected the resulting DRM card. Its own ROOT-A
also contains `virtio_gpu_dri.so` and Chrome's GBM/DRM dependencies. This is real
driver and frecon integration, but not a graphical-login result. Reven is
ChromeOS Flex and remains a separate profile; do not combine its userspace with
another board. See [the run record](reven-guest-integration.md).

All 17 embedded initramfs CPIO scans completed and found no GPU module or GPU
firmware entries. This makes the in-kernel built-in entries especially useful
for early DRM investigation, while loadable modules require later ROOT-A
availability. These scans do not establish successful device discovery,
`/dev/dri`, renderer selection, scanout, or a desktop.

The Ambassador and Nami KERN-A signed command lines contain `root=/dev/dm-0`
but no inline `dm=` table. That is not evidence that the original recovery
flow lacks a root mapping: ChromiumOS recovery reads the full KERN-B partition,
checks its hash against KERN-A's signed `kern_b_hash`, and reads the dm-verity
table from KERN-B. The locally preserved images have not yet been included in
the KERN-B binding audit. Neither board has been guest-booted, and the absence
of an inline KERN-A table still prevents treating KERN-A alone as a complete
direct-loader boot description. See [the recovery binding audit](recovery-boot-binding.md).

## Brask / Alder Lake profile candidate

The official [ChromeOS device list](https://new.chromium.org/chromium-os/developer-library/reference/development/developer-information-for-chrome-os-devices/)
identifies Lenovo ThinkCentre M60q Chromebox (`kinox`) as board and baseboard
`brask`, using Alder Lake. The [Brask recovery listing](https://cros.download/recovery/brask)
links the inspected original Google image to Google's download server. Brask
recovery packages cover multiple device profiles; no particular firmware or
PCI/GPU variant has been selected for execution.

The static image scan found i915 in ROOT-A `modules.builtin`, Alder Lake
`adlp_dmc` and `adlp_guc` firmware in ROOT-A, and Mesa's Intel Vulkan ICD
(`libvulkan_intel.so`) with its ICD JSON. It found no standalone `iris_dri.so`,
`crocus_dri.so`, or `i965_dri.so`. Chrome EGL/GLES and minigbm are present,
but the scan does not prove Chrome can render through this profile. The
embedded initramfs has no GPU module or firmware path. i915 is built in, but
the absence of its firmware from initramfs means early firmware availability
has not been established.

KERN-A requests `root=/dev/dm-0` and includes `cros_part_hash`, but has no
inline `dm=` verity table. The audited image's KERN-B supplies the
recovery root table and its relative reference resolves to ROOT-A. No Brask
guest run, DRM device, frecon monitor, scanout, or login has been demonstrated.
Keep Brask separate from Brya, Nissa, and other Alder Lake board profiles.

| Image | Chrome / platform build | Kernel | Kernel SHA-256 | Raw image SHA-256 | ROOT-A graphics and firmware evidence | Updater profiles |
| --- | --- | --- | --- | --- | --- | ---: |
| Beta | 159.0.8154.11 / 16883.10.0 | 6.6.147-09792-gc3031f3e2ec6 | `0e3275d77b20c7cc59022468e82e07784a228e27874f9d1eb58d84620653fe35` | `0646e7126bb27e615f449783b21f0dd01ccc1194c9911aaeab470fd9e0d8958d` | Intel Vulkan ICD; Alder Lake DMC/GuC firmware; no standalone DRI renderer | 35 |

The recovery ZIP SHA-256 is `214c85023384e5245f5e0884573b74ee4dbe8d38b8549826e886ab2fa25fa248`.
KERN-A and ROOT-A SHA-256 values are `c6d7f4c42112dfa01c955ad4606678c9db01bc21eb97bbda99e41d7dda01f77e`
and `47af9495796121f583804e7ca37dbe608e7b12054f219e6393fffb684a896fbd`,
respectively. Its embedded initramfs has 4,835 entries and no GPU module or
firmware paths. The firmware updater metadata lists 35 profiles; none was
extracted or executed.

## Soraka / HP Chromebook x2 profile candidate

The official [ChromeOS device list](https://new.chromium.org/chromium-os/developer-library/reference/development/developer-information-for-chrome-os-devices/)
identifies HP Chromebook x2 as board `soraka`, baseboard `poppy`, and
Kabylake-Y. The [Soraka recovery listing](https://cros.download/recovery/soraka)
links the inspected original Google image to Google's download server. This is
not the Google Pixel Slate (`nocturne`) profile, even though both share the
Poppy baseboard family.

The 16463.45.0 beta image is a useful Kaby Lake userspace candidate: i915 is listed
in ROOT-A `modules.builtin`, Skylake DMC and GuC firmware are present in
ROOT-A, and the ROOT-A includes Mesa's Intel Vulkan ICD (`libvulkan_intel.so`)
and its ICD JSON. The scan found no standalone `iris_dri.so`, `crocus_dri.so`,
or `i965_dri.so`; Chrome EGL/GLES and minigbm libraries are present, but their
presence alone does not prove a usable hardware renderer. The embedded
initramfs has no GPU module or firmware file, so it does not establish early
firmware availability. The kernel's built-in i915 entry and ROOT-A firmware
make early modesetting worth investigating, not demonstrated.

The separate stable 15886.44.0 Soraka image has a different renderer result:
the all-board scan found `/usr/lib64/dri/iris_dri.so` alongside built-in i915.
That stable image has now been guest-probed with the original KERN-B. Its first
unsupported i915 access is `GEN8_FUSE2` at BAR0+`0x9120`; the kernel did not
mount ROOT-B. See [the Soraka guest integration record](soraka-guest-integration.md).

For the 16463.45.0 beta image, KERN-A's signed command line has
`root=/dev/dm-0` but no inline `dm=` verity table. That image's signed KERN-B
contains a BLAKE2b-256 root table bounded within ROOT-A. The separate stable
15886.44.0 image has now been guest-probed and stops at `GEN8_FUSE2` before
mounting ROOT-B; no DRM device, frecon monitor, scanout, or login is
demonstrated. See the [stable Soraka integration record](soraka-guest-integration.md).
Do not combine Soraka userspace or firmware with Nocturne, Eve, or another
Poppy device.

| Image | Chrome / platform build | Kernel | Kernel SHA-256 | Raw image SHA-256 | ROOT-A graphics and firmware evidence | Updater profiles |
| --- | --- | --- | --- | --- | --- | ---: |
| Beta | 143.0.7499.114 / 16463.45.0 | 6.6.99-08929-g6b9c785a0720 | `eafc44e77b2dc754b8a46b3e9420e2c55fe7c89e2686c00c4caf1b5ef0ff3a9a` | `c8886076e6bad161d863fb037bdc8889217716df1ce32024999a7d1e3ef48c90` | Intel Vulkan ICD; Skylake DMC/GuC files; no standalone DRI renderer | 1 |

The exact recovery ZIP SHA-256 is `ad581d1dccded83b67721aa05b89065940ae3e29a785d5998e80d40b696e9825`.
KERN-A and ROOT-A SHA-256 values are `97e29be6526d6e7dfa6fa3bf64b5ee1bafd4b626581615bc92cda1942d5ff5db`
and `57564eff49be8572b34affb12979a05ee2572f41e9c88106e9e8eb7a40f729d9`,
respectively. The read-only scanners recorded 1,416 embedded initramfs
entries, with no GPU module or firmware paths.

## Coral / Santa profile candidate

The [official ChromeOS device list](https://new.chromium.org/chromium-os/developer-library/reference/development/developer-information-for-chrome-os-devices/)
maps the Acer Chromebook 11 (CB311-8H/8HT), codename `santa`, to the `coral`
baseboard and Apollo Lake. Coral recovery images contain multiple firmware
profiles, so the emulator target must identify one device profile such as
`santa`; `coral` alone is not a complete hardware identity.

The selected Santa AP's compressed `vbt-santa.bin` was decoded and validated
against the exact Coral kernel's i915 VBT parser. The identical VBT is present
in all three firmware regions; it is also shared by the AP's `astronaut` and
`epaulette` names, so it is not unique evidence for Santa's physical panel.
This supplies a real board-family configuration artifact, not a full Santa GPU
identity or working i915 device. Details and hashes are in the
[Santa VBT audit](santa-vbt-evidence.md).

The [current cros.download Coral listing](https://cros.download/recovery/coral)
provides Stable, LTS, and Beta recovery links that point to Google's download
servers. Three original Coral recovery channels were inspected. All have i915
built into the kernel, and none has an i915 module or i915 firmware in its
embedded initramfs. All KERN-A command lines name `root=/dev/dm-0` but omit an
inline `dm=` table. Each preserved image's KERN-B supplies its
recovery-specific table, and the three Coral tables pass the KERN-A/KERN-B/
ROOT-A binding audit. These are recovery images, not proof of normal firmware
boot or successful guest execution.

The Stable image's `i965_dri.so` is a plausible family match: the pinned
[Mesa i965 PCI ID table](https://cgit.freedesktop.org/mesa/mesa/tree/include/pci_ids/i965_pci_ids.h?id=2dce0e94a3debe8d514a67dccad2505524c7d642)
includes Broxton IDs `0x5A84` and `0x5A85`, used by Apollo Lake graphics. This
does not establish which PCI ID the selected Santa device exposes.

The Coral Stable updater contains an AP image for the exact `santa` device
profile. Extracting it read-only gives AP SHA-256
`be7a21f9ad0e788726662abffb79436024f4bb9f0c5c0d1409eb0ce3ed3c6af5` and GBB
recovery-key SHA-256
`49862b83b83fa81291085e58d4878f95683fd20291fc5b321e70b65009aae8bf`. The
native vboot verifier accepts Coral Stable KERN-A under this key; KERN-A
partition SHA-256 is
`60f4f0f9c5ca84a55391604c7ee3a980c0c7f7ccc8805f5f828f445e2d823f4d`. This
establishes a profile-matched recovery-key check, not AP authenticity, normal
firmware boot, or an executed Santa guest. The exact Santa PCI identity,
firmware/VBT programming, and chipset topology still need source-backed
extraction before a coherent guest profile can be attached.

| Channel | Chrome / platform build | Kernel | Kernel SHA-256 | Raw image SHA-256 | ROOT-A graphics evidence | Firmware profiles |
| --- | --- | --- | --- | --- | --- | ---: |
| Stable | 126.0.6478.178 / 15886.44.0 | 5.10.216-24917-gf16c23f03eb6 | `0e3980995f715556c3d0f3a977a1f09446a404c96b55f8328168b174965b0b1c` | `1749edc904b35140071ef0c7a86559dadc726c12caa9f7c15eaaccfb513f5fc1` | `i965_dri.so` (12,228,040 bytes), Chrome `libEGL.so` and `libGLESv2.so`; BXT DMC 1.07 and GuC 62 files present | 18 |
| LTS | 150.0.7871.289 / 16700.70.0 | 5.10.237-26375-g3268c1d2e20a | `2583c1b9adf5a170fb1b9b3418d121d9a03e9d7260ca01ba88a0d309b62dbb75` | `392282a334f305df4f9a936b94f30c5ccea86896d3d1afff9c69fcc4a6afe8f0` | Chrome `libEGL.so` and `libGLESv2.so`; no standalone DRI renderer or `/lib/firmware/i915` files found | 46 |
| Beta | 159.0.8154.11 / 16883.10.0 | 5.10.262-26501-g1588f1800042 | `0833f6c29959470f0832463befc5d31b3ac43189bb7e815e621fb5870213711b` | `08bf9e46905f30fd7066e4c34e47a923d395ac6dd043fc14b189bd69646e4da6` | Chrome `libEGL.so` and `libGLESv2.so`; no standalone DRI renderer or `/lib/firmware/i915` files found | 46 |

For each channel, `modules.builtin.modinfo` lists BXT DMC 1.07, GuC 62.0.0, and
HuC 2.0.0 firmware names. The Stable ROOT-A has DMC and GuC files but no HuC
2.0.0 file; the LTS and Beta ROOT-A images have none of the BXT i915 files at
the expected path. This is inventory evidence only: the kernel metadata lists
firmware supported by the driver, not proof each file is required for modeset.
The modern LTS/Beta images retain Chrome's EGL/GLES libraries, but without a
guest run it is unknown whether those libraries can render through the virtual
device without the missing DRI path.

The recovery firmware updater contains 18 profiles in Stable and 46 in each
newer channel. The `santa` profile is present in all three. No particular AP/EC
profile has been selected for execution, and no Coral/Santa guest boot, `/dev/dri`,
scanout, or graphical login has been demonstrated. The next useful step is to
establish Santa's firmware-managed dm-verity arguments before a guest attempt.

## Firmware package metadata

The updater bundles in all 17 downloaded ROOT-A images were scanned read-only.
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
| Coral Stable | Complete | 18 | Includes `santa` and other Coral-family profiles. |
| Coral LTS | Complete | 46 | Includes `santa` and vendor/model-specific variants. |
| Coral Beta | Complete | 46 | Includes `santa` and vendor/model-specific variants. |

The scan parsed 15 ZIP manifests, with 669 profile records, plus Link's one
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
| Coral Stable | `de551a44cca628cbc50dceba2402ab74c18de0414cb4543e009d926a038364a7` | 36 | 18 profiles, including `santa` |
| Coral LTS | `9147836ac0fe89d6645be612c07676196747768ae772eaabf2e954323796a095` | 92 | 46 vendor/model-specific profiles |
| Coral Beta | `420e85cb23f9a8b6e5ac4404471b80682b243b45d53cb566ab497c15051c0336` | 92 | 46 vendor/model-specific profiles |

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
| Coral Stable | `1749edc904b35140071ef0c7a86559dadc726c12caa9f7c15eaaccfb513f5fc1` |
| Coral LTS | `392282a334f305df4f9a936b94f30c5ccea86896d3d1afff9c69fcc4a6afe8f0` |
| Coral Beta | `08bf9e46905f30fd7066e4c34e47a923d395ac6dd043fc14b189bd69646e4da6` |
| Soraka Beta | `c8886076e6bad161d863fb037bdc8889217716df1ce32024999a7d1e3ef48c90` |
| Brask Beta | `0646e7126bb27e615f449783b21f0dd01ccc1194c9911aaeab470fd9e0d8958d` |
| Rammus Beta ZIP | `b2017b2ab989cfdf4f36bf21edd3f06123b59a606eefce670291aa95b9b6a9d8` |
| Rammus Beta raw recovery | `8fce4ca402aa5e1732526fcc83ce5d67c169777f00eac23c38678c87dce8ab28` |

## Rammus / Leona recovery-key verification

The Rammus recovery image is ChromeOS 16883.10.0 beta (`Linux
5.10.262-26501-g1588f1800042`). Its built-in i915 driver, ROOT-A EVDI module,
and Intel Vulkan ICD are present, but no standalone DRI renderer was found.
Skylake DMC/GuC firmware is in ROOT-A, while the embedded initramfs has no GPU
modules or firmware. Firmware updater metadata in the selected AP image
contains `leona` and `shyvana` profiles; the AP bytes inspected here are the
`leona` stock AP image (SHA-256
`6e8d551811667a15eddddcf5a5eacb4b8e8f983e015ea42e944e224462eb152f`). The
Rammus family includes distinct device profiles, so this does not establish
that the selected AP image is the matching AP for every Rammus recovery device.

The AP image's FMAP GBB recovery key (SHA-256
`a6f137aea280c26fdbcc3156bb3d8091b4028bf912c71a7cf2c32252d729d15a`) verifies
the original recovery KERN-A with the pinned native vboot verifier. KERN-A's
partition SHA-256 is
`db912d76ae9d477ff62cff7e2d0972759cad994dd3bbad856370503e9bd2d9ff`; the
recovery image SHA-256 is
`8fce4ca402aa5e1732526fcc83ce5d67c169777f00eac23c38678c87dce8ab28`. The
reusable read-only command is:

```powershell
.venv-tools/Scripts/python.exe tools/verify_recovery_kernel.py `
  --ap images/rammus-leona-stock-ap.bin `
  --image images/chromeos_16883.10.0_rammus_recovery_beta-channel_RammusMPKeys-v10.bin `
  --output logs/rammus-leona-recovery-kern-a-verification.json
```

This is a narrowly scoped recovery signature check using the supplied GBB
recovery key. It does not authenticate the AP image, execute firmware, establish
normal-mode Verified Boot, validate rollback state, construct the firmware's
dm-verity mapping, mount ROOT-A, or demonstrate a guest boot, DRM device, or
login. No direct boot was attempted because KERN-A does not provide the
required root mapping inputs for this loader.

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
