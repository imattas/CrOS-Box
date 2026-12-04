# All-board ChromeOS graphics package scan

## Scope and reproducibility

On 2026-12-03, CrOS-Box fetched the newest stable-channel Google recovery
image for each board in the public recovery catalog (newest available channel
for a board with no stable record). The catalog supplied the URLs; image bytes
came directly from Google's recovery host. All 144 images were downloaded,
unpacked, and SHA-256 recorded. A read-only scan of KERN-A and ROOT-A completed
for all 144 images with no image or filesystem errors.

The complete image URL/version/hash manifest and scan output are local ignored
artifacts at `logs/all-board-recovery-downloads.json` and
`logs/all-board-graphics-inventory.json`. The recovery images and extracted
firmware are under ignored `images/` paths; none are committed. Re-fetch the
current catalog with:

```powershell
.venv-tools/Scripts/python.exe tools/fetch_all_board_recoveries.py --workers 4
```

The committed [metadata-only graphics index](all-board-graphics-index.json)
preserves the selected recovery URL, image hash, KERN-A/ROOT-A hashes, and
per-image driver/renderer inventory for all 144 board IDs. It contains no
recovery image or firmware bytes.

The scan uses `tools/inventory_online_graphics.py`. In 36 older kernel images,
the Linux setup-header location could not be validated. For those images only,
the scanner reports no kernel binary hash and reads the bounded command-line
config address from the ChromeOS vboot preamble. ROOT-A scanning still
completed. This fallback does not claim that the kernel binary header is
valid. Its bounds and failure behavior are tested in
`tests/test_kernel_config_fallback.py`.

The 2026-12-04 ELF pass examined unified Gallium libraries in the same 144
ROOT-A filesystems. The scanner uses `llvm-readelf`. Each inspected regular
Gallium library has a `dri_driver_exports` array on its `renderer_paths`
entry. The array contains defined, public `__driDriverGetExtensions_*`
function exports. Undefined imports, hidden symbols and strings embedded in
binaries do not count. An empty array records a successful ELF inspection
without an export of that form. An inspection failure records
`elf_inspection_error`.

In the compact index, `root_a_unified_dri_renderers` carries each matching
library's ROOT-A path, byte count, SHA-256, and export list. Rows without a
matching regular Gallium library omit the field. The original
`root_a_renderer_driver_files` and `root_a_renderer_file_count` fields keep
their filename-based meanings and historical counts.

## Aggregate findings

The scan records ROOT-A `modules.builtin`, ROOT-A kernel modules, graphics
renderer files, and the command line extracted from KERN-A when supported. A
`.ko` path in `modules.builtin` denotes a built-in driver; it is not evidence
of an external module load. Counts below describe catalog images, not distinct
physical models or successful driver initialization.

| ROOT-A package evidence | Images |
| --- | ---: |
| `i915` in `modules.builtin` | 103 |
| `amdgpu` in `modules.builtin` | 4 |
| `virtio-gpu` in `modules.builtin` | 1 |
| `udl` in `modules.builtin` | 141 |
| DRI `.so` files under a Mesa DRI directory | 83 |
| `i965_dri.so` | 72 |
| `iris_dri.so` | 5 |
| `radeonsi_dri.so` | 5 |
| `virtio_gpu_dri.so` | 1 |
| Unified Gallium library inspected | 29 |
| Iris export in unified Gallium library | 27 |

These signals do not prove that the renderer matches the board's physical GPU,
that the required firmware is available before probe, or that Chrome selects
the renderer. Embedded-initramfs contents, GPU identity, ACPI/platform
contracts, and guest behavior are separate evidence gates.

## Best next GPU profiles

### Reven / VirtIO GPU

The newest image in this scan is Reven 16868.29.0, Linux
`6.12.100-01499-gc4171a445c06`:

| Artifact | SHA-256 |
| --- | --- |
| Recovery image | `0bc99ccb10a94f4ce877228d2aa7088b5770ab356ca405285284dff3470db89d` |
| KERN-A partition | `dde121ba09e6e9316b13213aa7b8d9665b7d3c676f51a9f77f557aaf5c383f74` |
| ROOT-A partition | `bf01d7ad8cc65f51de0b16bf706af75f4899e93f26cb876a6dfd9ff3a076c0a5` |

Its matching ROOT-A lists built-in `virtio-gpu` in `modules.builtin` and
contains `/usr/lib64/dri/virtio_gpu_dri.so`. The embedded initramfs has no
separate VirtIO GPU module, which is consistent with the built-in listing. The
same profile has already demonstrated original VirtIO DRM initialization,
frecon display ownership, and host scanout on the 16868.24.0 image; the
16868.29.0 has also been booted; it presented 795 host scanout frames at
1024x768. The earlier guest run still did not reach login, and its
direct-kernel path enters Developer Mode.
See [Reven guest integration](reven-guest-integration.md) and
[Reven profile evidence](reven-profile.md).

**Next:** investigate Reven userspace graphics startup and the frecon
`drmSetMaster` lockdown failure with a writable same-image target. Do not call
this normal-mode boot or desktop support; Reven is ChromeOS Flex.

### AMDGPU / RadeonSI profiles

The four images with both ROOT-A built-in AMDGPU and `radeonsi_dri.so` are
Grunt, Guybrush, Skyrim, and Zork. Reven also bundles `radeonsi_dri.so` as part
of its multi-driver renderer package, but its matching built-in GPU driver is
VirtIO. The four AMD images remain distinct hardware profiles. Their
`modules.builtin.modinfo` entries describe firmware requirements for many
AMDGPU ASICs; a simple string comparison against ROOT-A paths is not a
board-specific firmware-availability proof. Grunt's existing analysis also
found Stoney firmware data embedded in the kernel ELF. Do not promote these
profiles until each kernel, firmware set, and board GPU identity are correlated.

### Intel i915 profiles

The images with an i915 built-in listing span multiple generations and
renderer packages. Five images contain `iris_dri.so` (Eve, Kalista CFM,
Nautilus, Reven, and Soraka); 72 contain `i965_dri.so`. Atlas has built-in
i915 and an Iris export in `libgallium_dri.so`. The independent
[Coral Beta Babymega audit](coral-babymega-16883.23-i915-candidate.md) maps
an Iris export to the built-in i915 driver's Apollo Lake GPU support and
identifies the matching built-in DMC firmware.

## Normal mode and sign-in boundary

No new image in this scan demonstrates normal-mode Verified Boot or Google
account sign-in. The Reven runs used a direct kernel load and entered the
original Developer Mode transition. A static audit of the newer Reven image
found CrdyShim, signed CrdyBoot, and an embedded vboot kernel key. Offline
checks verified the CrdyShim-to-CrdyBoot signature and authenticated KERN-A,
but no UEFI application or SecureBoot variable has been executed in CrOS-Box.
Reven is also a ChromeOS Flex image and is not being promoted as a non-Flex
Chromebook target. Details and exact hashes are in
[the Reven UEFI chain audit](reven-uefi-chain-audit.md).

For the per-board embedded-initramfs, module-alias, udev-trigger, and ROOT-A
module-loading comparison, see [the all-board driver-loading audit](all-board-driver-loading.md).

For other boards, this pass records recovery-image firmware packages and
graphics packaging but has not executed each board's firmware or kernel. A
board cannot be called normal-mode capable based on image acquisition or
offline signature checks alone.

## Evidence levels

- **Component inventory:** all 144 downloaded images have exact local hashes
  and a read-only KERN-A/ROOT-A graphics scan.
- **Guest integration:** previously demonstrated only for the documented
  board/image runs; the 144-image scan adds no guest boot results.
- **Functional completion:** no new graphical-login or account-sign-in result.
