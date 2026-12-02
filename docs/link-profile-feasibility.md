# Separate Link profile: initial feasibility evidence

Inspected 2026-11-18. This is a candidate assessment, not an implemented or
boot-tested profile. Gumboz's unknown NBIO strap and ASF01 behavior are unchanged.

## Original software obtained and inspected

Google's recovery catalog at
https://dl.google.com/dl/edgedl/chromeos/recovery/recovery.conf lists Google
Chromebook Pixel, HWID pattern `^LINK .*`, build `10895.78.0`:

https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_10895.78.0_link_recovery_stable-channel_mp-v5.bin.zip

The downloaded archive is 897748412 bytes. Its SHA-1
`2c53f8343d1d12f9a3e217b888e1381e707ca52f` matches the catalog. This checksum
comparison is not a firmware signature verification.

The extracted, unmodified image is 2348827136 bytes, SHA-256
`577740062673923b63e03558171863ef8c17ea4194dd69f835a54126c8f48571`.
The catalog snapshot (`downloads/profile-research-recovery.conf`) has SHA-256
`e44c76e956a9bef70e1dfdf3aa083c07757e0f7e733a36c7d7c5994fc704b22e`.

Read-only inspection used the existing `inspect_installed.gpt` CRC checks on
both GPT headers and entry arrays, then `dissect.extfs` over ROOT-A. The generated
inventory is `logs/link-stock-graphics-inventory.json`.

Observed in the original root filesystem:

- `/etc/lsb-release`: official stable Link R69, `10895.78.0`, mp-v5 keys.
- `/lib/modules/3.8.11/modules.builtin`: i915, DRM/KMS helper, UDL and VGEM.
- `modules.dep`: loadable Cirrus DRM/TTM and EVDI.
- `/usr/lib64/dri`: `i965_dri.so`.
- Built-in AHCI/libahci, TPM/TIS and virtio-scsi; loadable virtio-blk,
  virtio-net and e1000/e1000e.
- Neither module inventory lists NVMe. The original configuration subsequently
  recovered from `configs.ko` explicitly disables it; see below.
- No top-level Chrome installation filename matched SwiftShader, EGL, GLES or
  GPU. This does not prove absence of a software rendering implementation.

Inventory hashes: modules.builtin
`746948aa0307c49643b11e1eedadb1a10bab4674186d858ed32c6961dd120a1a`;
modules.dep
`a19e698430e441044afc5616ca60a08d333a59af670c43e671691a49d91a0ff8`.

## Original kernel extraction

Both GPT copies agree. The existing ChromeOS kernel container parser extracted
the setup header, body and original command line from both kernel partitions.
These are read-only container checks, not signature verification or installation.
The report is `logs/link-stock-kernel-inventory.json`.

| Partition | Partition SHA-256 | Reconstructed bzImage SHA-256 |
| --- | --- | --- |
| KERN-A | `b6aabf0f2e38ccf77ba79e443f9e546c9306f561279dda5b0ebceedef418456b` | `73b536f5c0ef2ea51876d7b3df3321726e3ae7b0915886de5fe062e0c4940ab3` |
| KERN-B | `74289f002f32f2cbf49def658bc90f4fb71c4918524329ccfaac6ab8da306a42` | `c774d88b666f65c9bb4e3076069eaddea70438cfaa1aee87c57cd5e67169e105` |

KERN-A explicitly contains `cros_recovery`. KERN-B instead supplies
`init=/sbin/init root=/dev/dm-0`, with a verity mapping of 2539520 sectors,
payload and hash-tree device `PARTUUID=%U/PARTNROFF=1`, hashstart 2539520,
SHA-1 root digest `baa30b493e7dca0c15eaddf49405dcb1f37101d7`, and salt
`c8f1d0aca4b2a0293089d98433d4a1c848cfaa815b5f6480fb4438fa821c8613`.
Its original arguments also request `i915.modeset=1`, `tpm_tis.force=1` and
`tpm_tis.interrupts=0`. These are recorded arguments, not proof that the current
VMM satisfies their dependencies. Installation must preserve the correct
partition relationships; blindly booting recovery KERN-B in place is not an
installed-system test.

The KERN-B gzip payload decompresses successfully to 14717604 bytes. Its banner
identifies Linux 3.8.11, built October 3, 2018, and embedded build paths identify
`chromeos-kernel-3_8-3.8.11-r733`. No `IKCFG_ST` marker was found in either
extracted kernel or its successfully decompressed gzip content. ROOT-A has no
`/boot` or `/usr/src` directory. An exact kernel configuration has therefore not
been recovered by scanning the kernel images alone. The follow-up below resolves
this through the stock configuration module.

### Exact configuration recovered from the original module

The R69 release overlay's `chromeos-kernel-3_8-3.8.11-r733.ebuild` pins kernel
commit `4e8877d9fb53d62ccb8f1be73f3d11452f6fb495`:
https://chromium.googlesource.com/chromiumos/overlays/chromiumos-overlay/+/refs/heads/release-R69-10895.B/sys-kernel/chromeos-kernel-3_8/chromeos-kernel-3_8-3.8.11-r733.ebuild

The package revision agrees with the embedded build path, but the stronger
configuration evidence comes directly from the downloaded Google image.
The source's `CONFIG_IKCONFIG=m` led to inspecting
`/lib/modules/3.8.11/kernel/kernel/configs.ko` in ROOT-A. Its `IKCFG_ST`/`IKCFG_ED`
payload decompresses successfully into `logs/link-stock-kernel.config`.

- Original module SHA-256:
  `70830ef0dfdcb8c0b7d05e03372af4d284c32105da9957b4e842a18897f96ea6`.
- Extracted config SHA-256:
  `f39a1d107bf025d00a7460ee47bc11184450b6e5674049e58d6a3f5329e64ef8`.
- `# CONFIG_BLK_DEV_NVME is not set`.
- `CONFIG_SATA_AHCI=y`.
- `CONFIG_TCG_TPM=y` and `CONFIG_TCG_TIS=y`.
- `CONFIG_DRM_I915=y`, `CONFIG_DRM_I915_KMS=y`, and
  `# CONFIG_DRM_I915_FBDEV is not set`.

Decision: the existing NVMe-only disk attachment cannot serve this stock kernel.
A Link profile requires a supported storage device; AHCI is a confirmed built-in
driver candidate. This is a new device implementation requirement, not a reason
to patch the guest or substitute an initramfs. No AHCI hardware contract or
working controller is claimed by finding its driver.

## Published hardware contract

### Original firmware artifacts

The stock `/usr/sbin/chromeos-firmwareupdate` is a shell archive, not the ZIP
format used by the Gumboz updater. It was parsed as data only: the `bios.bin`
and `ec.bin` uuencoded gzip members were decoded with gzip CRC verification.
No shell script or updater binary was executed.

| Artifact | Bytes | SHA-256 |
| --- | --- | --- |
| Updater | 7751171 | `021a2f1bbb7d67fa01e04d32e55e31eb8e0e24def0a787b6701407e8c62633c7` |
| AP image | 8388608 | `3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90` |
| EC image | 260096 | `0fea2ea546fefcb00ff5ee016ece09da8861a16086c3da7371dc50928d4c435a` |
| CBFS config | 4452 | `6e21fa6991bb4e20f56063ce8608b6c75fd1cca64252a1b8d401ab3ce180b3d8` |
| Graphics option ROM | 65536 | `285ec9c68ab9e419cbe62762e89e963ceea9c956466937b77b1c770357a2f7d6` |

Updater targets: AP `Google_Link.2695.1.169`; EC `link_v1.2.145-352afa8`.
Artifacts are preserved as `images/link-stock-ap.bin`, `images/link-stock-ec.bin`,
`images/link-pci8086-0106.rom` and `logs/link-cbfs-config.raw`.

The cros.download recovery catalog also lists the Link recovery image
`10895.78.0`. Static extraction from its legacy GNU shar firmware updater
reproduces the AP and EC artifacts byte-for-byte: AP SHA-256
`3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90`, EC
SHA-256 `0fea2ea546fefcb00ff5ee016ece09da8861a16086c3da7371dc50928d4c435a`.
The AP contains two checksum-valid `8086:0106` PCI option ROM copies at offsets
`0x40aeb8` and `0x70fd78`; both have SHA-256
`285ec9c68ab9e419cbe62762e89e963ceea9c956466937b77b1c770357a2f7d6` and
match `images/link-pci8086-0106.rom` byte-for-byte. This independently confirms
the provenance of the already-pinned Link firmware and ROM artifacts; it does
not change the Link guest's CPU-emulation or ioremap blockers.

`tools/extract_recovery_firmware.py` now parses this older shell-archive format
statically. It decodes only the named BIOS/EC uuencoded gzip members and never
executes the updater. The format regression is covered by
`tests/test_extract_recovery_shar.py` and the native Windows suite.
Recovery catalog: [cros.download](https://cros.download/recovery).

The embedded config records coreboot revision
`277622db171f0cec82dc7beec437111896730d41`, Ivy Bridge northbridge, Intel C216
southbridge, `CONFIG_TPM=y`, and VGA ROM execution. The exact revision's
`src/mainboard/google/link/devicetree.cb` was not accessible at the attempted
Chromium coreboot Gitiles URL (NOT_FOUND); do not treat another revision as an
exact match.

Two CBFS `pci8086,0106.rom` entries have identical hashes. Their PCIR vendor/device
fields are 8086:0106 and a `$VBT` signature occurs at byte 2736. That is an option
ROM identifier, not sufficient evidence of the physical GPU's PCI identity.
The VBT structural findings follow below; panel interpretation remains pending. The config's TPM
enable flag likewise does not establish a TPM generation or complete interface.

A separately published Link device tree at coreboot revision
`4bef46f6aa2be4e5ede97541673685ff6e1c3795` enables SATA at PCI 1f.2, sets
`sata_ahci=1`, and `sata_port_map=1`. This supports investigating AHCI but has
not been matched to the recovered firmware revision:
https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/4bef46f6aa2be4e5ede97541673685ff6e1c3795/src/mainboard/google/link/devicetree.cb

Intel's public AHCI 1.3.1 specification supplies a generic controller contract:
https://www.intel.com/content/dam/www/public/us/en/documents/technical-specifications/serial-ata-ahci-spec-rev1-3-1.pdf
Chipset-specific identity, capabilities and quirks must be established separately.

### VBT structural inspection against the pinned i915 source

Inspected `drivers/gpu/drm/i915/intel_bios.c` and `intel_bios.h` at kernel
`4e8877d9fb53d62ccb8f1be73f3d11452f6fb495`. Source SHA-256 values:

- intel_bios.c: `494fb463ea118aed415d576fe48d2a93663604c6361a16a991846ae9775d3d5c`.
- intel_bios.h: `773d571f63dfbeac75e17f6550209f6fe4bbcbc7f38c08b12d8593090c09e7bb`.

The original option ROM contains VBT version 100 at offset 2736, header length
48 and total length 4280. Its BDB starts 48 bytes into the VBT, has version 166,
and declares 4232 bytes. All 36 blocks fit inside the BDB and terminate exactly
at its declared end. General definitions declare eight 33-byte child-device
records. The panel-options byte selects panel index 2; this is not yet a decoded
panel timing, EDID, or proof of the physical connected display.

The full 65536-byte ROM's byte sum modulo 256 is zero. The declared VBT's byte
sum modulo 256 is **105 (0x69)**, not zero. Therefore do not call this a passing
VBT checksum validation. The pinned `intel_parse_bios()` selects a VBT from
OpRegion or searches the mapped PCI ROM for its signature, then invokes its
block parsers without checking this checksum. This source observation does not
establish firmware behavior or successful guest parsing. No original bytes were
changed to normalize the checksum.

Detailed block offsets and sizes: `logs/link-vbt-inventory.json`. These results
provide structural evidence only. Next decode the selected panel's timing and
child-device routing according to the same original parser before defining an
emulated display connection.

### Selected timing and connector dependencies

The pinned `get_lvds_dvo_timing()` computes a 66-byte LFP entry stride from
the first two pointer entries, then adds the first entry's relative DVO offset.
For panel index 2 this reaches BDB offset 2998, agreeing with that panel's direct
pointer. The 18-byte timing lies entirely within block 42:
`641900404100263018883600000000000018`.

Applying the original `fill_detail_timing_data()` field definitions gives:

| Property | Value |
| --- | --- |
| Pixel clock | 65000 kHz |
| Horizontal display/start/end/total | 1024 / 1048 / 1184 / 1344 |
| Vertical display/start/end/total | 768 / 771 / 777 / 806 |
| Sync polarities | Negative horizontal and vertical |
| Calculated nominal refresh | 60.003840 Hz |

No htotal/vtotal correction in the original parser is needed for this entry.
This is the selected VBT mode, not a recovered physical-panel EDID or proof of
the resolution used by real Link hardware.

Of eight child records, only record 0 has nonzero device_type: handle 0x0008,
type 0x1022, dvo_port 4, ddc_pin 0. The original `parse_device_mapping()` skips
the seven type-zero records. In particular, record 1's port value 9 must not
be promoted into an active connector: its type is zero. None of the records
satisfies `intel_dpd_is_edp()`'s exact port-9/type-0x78c6 condition. This says
nothing by itself about CPU-port eDP detection, which requires other state.

The matching `intel_dp.c` first reads DPCD for an eDP connector and destroys the
connector if that read fails. It then reads EDID, preferring its preferred mode;
the VBT mode is a fallback if no fixed mode was obtained. Therefore the VBT
alone cannot supply the display hardware contract: AUX transactions, DPCD,
panel power sequencing and connector detection still require implementation
and evidence. Do not fabricate successful link training or infer a physical
EDID from this fallback timing.

Detailed decoded values: `logs/link-panel-inventory.json`.
Pinned `intel_dp.c` SHA-256:
`1ef799b08df137e245f1e329d33609397cfaae267724e93fe578be1bbd5acc0e`.

Chromium's device reference identifies Link as Ivy Bridge:
https://www.chromium.org/chromium-os/developer-information-for-chrome-os-devices/

Intel publishes Ivy Bridge graphics manuals covering PCI, memory interfaces,
render and blitter commands, execution-unit ISA, and north/south display:
https://www.intel.com/content/www/us/en/docs/graphics-for-linux/developer-reference/1-0/intel-core-processor-2012.html

The PCI and north-display PDFs are accessible at:

- https://cdrdv2.intel.com/v1/dl/getcontent/690914
- https://cdrdv2.intel.com/v1/dl/getcontent/690915

These are family documentation, not evidence of Link-specific fused values,
panel identity, firmware state or a complete virtual hardware configuration.

## Decision and next gates

### Storage implementation requirements from the original driver

Pinned source: kernel `4e8877d9fb53d62ccb8f1be73f3d11452f6fb495`,
`drivers/ata/{ahci.c,libahci.c,ahci.h}`. Downloaded source SHA-256:

| File | SHA-256 |
| --- | --- |
| ahci.c | `bd80d4ed50f14cca43c922500a35d4d1041cdcebf9cbdce6b04ca42b7cfa1b74` |
| libahci.c | `ca321ecf158424510c39ec3e06ec7032e8f6893bc222d357b24af1426d35bf22` |
| ahci.h | `61f61457aa9e58f59ebbbfc5ba24aadc1bdd66916e3b0c246950a0aebce07b6f` |

The driver lists Intel Panther Point AHCI IDs 1e02 and 1e03, and a generic AHCI
class match. These are supported IDs, not proof of Link's exact silicon ID.
The published board-test observation below separately establishes `8086:1e03`
on one Link running replacement firmware; it does not close the full profile.
For the ordinary PCI AHCI path, `ahci_init_one()` maps ABAR, tries MSI with INTx
fallback, saves capabilities and the port map, configures DMA, resets and
initializes the controller, then activates the ATA host.

### Published Link board-test observation

The [coreboot board-status repository](https://review.coreboot.org/board-status.git)
at commit `74c33f8bbe32b465b7383174c278577ecbdeebd3` contains
`google/link/4.0-6588-g4acd8ea-dirty/`. Its kernel log pairs `GOOGLE Link/Link`
with SATA controller `8086:1e03`, BDF `00:1f.2`, class `010601`. It reports AHCI
version `0001.0300`, 32 slots, six ports and implemented-port mask `0x1`.
The accompanying config selects Google Link and Intel C216. The log also records
GPU `8086:0166` and a SanDisk i100 32GB disk. This is a published hardware
observation, not a PCI ID inferred from a driver match table.

Provenance, extracted-file hashes and limits are in
[link-pci-evidence.json](link-pci-evidence.json). Original Git blobs were extracted
without checkout and checked against their object IDs. The repository includes
Windows-invalid timestamp paths elsewhere; checkout failed, but object reads and
hash validation succeeded. Console/timestamp files contain absence messages,
not firmware execution traces.

The observed firmware is replacement coreboot `4.0-6588-g4acd8ea-dirty`, dated
September 4, 2014, with Fedora Linux 3.17.7. It is not the selected Google firmware.
PCI revision, subsystem IDs, complete CAP/CAP2 values and register reset defaults
remain unestablished. Its ABAR address is a runtime allocation. Do not copy
decoded optional capability flags into the emulator until their behavior exists.
This narrows the identity research; it does not authorize a complete chipset
compatibility claim or establish stock firmware state.

The same log records LPC `8086:1e5d`. Intel's
[326777-015 identification tables, pages 12-13](https://www.intel.com.tw/content/dam/www/public/us/en/documents/specification-updates/7-series-chipset-pch-spec-update.pdf)
map that ID to **HM75**, and `1e03` to mobile AHCI. Thus the observed board's
chipset SKU is interpreted as HM75; `CONFIG_SOUTHBRIDGE_INTEL_C216` names a family
implementation, not proof of a desktop/server C216 chip. The table's C1 revision
value `04` is conditional stepping information, not a revision read from this log.
This distinction prevents selecting the wrong SKU's port rules.

### Original driver requirements (continued)

Required observable behavior includes:

1. AHCI enable and global reset: `ahci_reset_controller()` sets HOST_RESET and
   polls for it to clear within one second, then reenables AHCI and restores
   saved configuration. Clearing a bit must reflect completed reset semantics.
2. Intel-specific PCI PCS: `ahci_pci_reset_controller()` reads word 0x92 and ORs
   in implemented ports. A generic register array with no PCS contract is not
   sufficient to claim an Intel chipset model.
3. Engine lifecycle: clearing ST causes CR to clear after command processing
   stops; clearing FRE causes FR to clear after FIS reception stops. The original
   driver explicitly polls these states. Completion bits must follow real state.
4. DMA setup: command-list and received-FIS base addresses are programmed before
   FRE and ST. Address width follows the advertised capability. Parse command
   headers, command tables, FIS and PRDT entries with bounds validation and actual
   transfers; never signal completed I/O without the corresponding transfer.
5. Interrupt/error handling: initialization reads and acknowledges SError and
   port interrupt status, clears the host port bit, then enables host interrupts.
   Implement the specification's bit semantics and interrupt recomputation.
6. ATA discovery, capacity reporting, reset and read/write/flush behavior must
   agree with the actual disk backend. The existing NVMe engine cannot simply
   be exposed under an AHCI class code.

These are driver-derived requirements, not a complete AHCI specification. The
attempted direct Intel PDF download returned Access Denied; no local validated
specification PDF is claimed. A subsequent browser-tool read successfully opened
the 137-page Intel AHCI 1.3.1 PDF, including its reset and engine rules. The
implementation sequence is recorded in
`docs/superpowers/plans/2026-11-18-ahci-storage.md`.
The exact coreboot revision also returned NOT_FOUND
at the Chromium repository root, ruling out only a wrong file path at that URL.
Continue establishing the controller contract before adding guest-visible
register behavior. Tests must cover reset during pending I/O, malformed DMA,
disk bounds, readonly protection, errors, and interrupt acknowledgement, followed
by the required full Windows regression suite and a separate original-Link boot.

Link merits a separate feasibility track because original software and detailed
graphics documentation are available. It is not yet a selected replacement for
Gumboz, nor evidence that Intel GPU emulation will be small or easy.

Before implementing a Link device profile:

1. Kernel configuration and container boot arguments are extracted. Establish
   the Link storage hardware contract and implement a supported controller:
   stock NVMe support is disabled and AHCI is built in.
2. Inventory the original firmware/VBT, board identity and TPM generation.
   Do not reuse Gumboz ACPI, TPM or graphics identity without evidence.
3. Pin the matching i915 source and trace its first initialization requirements
   against the Intel manuals, including memory reservations and display setup.
4. Establish original userspace rendering requirements. A Cirrus module alone
   does not prove Chrome can render or present through it; a synthetic Cirrus
   platform would also be distinct from faithful Link hardware.
5. Demonstrate installed-system boot, then original DRM/KMS initialization,
   rendering, scanout and input separately. Present-day sign-in and service
   compatibility of R69 remain untested.

This inventory did not execute a Link kernel or establish a desktop/firmware
handoff. A subsequent [loader probe](link-loader-probe.md) executed original
KERN-B on the existing Gumboz harness and reached kernel entry after correcting
the Linux handoff GDT. That is not a Link hardware profile or disk discovery.
