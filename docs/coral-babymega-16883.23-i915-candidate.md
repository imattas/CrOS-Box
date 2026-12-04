# Coral Beta 16883.23.0 on ASUS Babymega

Coral Beta has a packaging path for Apollo Lake graphics. The recovery image
contains built-in i915, built-in Broxton DMC firmware, and Mesa Iris. ASUS
Chromebook CX1100CNA is the named Babymega candidate for a diagnostic i915
probe. Guest behavior and a complete board profile remain unverified.

## Recovery and kernel

ChromiumDash's 2026-12-04 serving-build snapshot listed Coral Beta 16883.23.0
(Chrome 159.0.8154.54). Higher Dev and Canary versions were listed as
serving builds. The public recovery catalogs did not list corresponding
recovery packages, and requests for the Dev and Canary filenames returned
HTTP 404. Google served the Beta recovery ZIP with HTTP 206 for sampled
ranges at the start, middle, and end of the 872,324,598-byte file. All three
ranges matched the preserved ZIP. Decompressing its member produced the
preserved image hash. [Google serving builds](https://chromiumdash.appspot.com/cros/fetch_serving_builds?deviceCategory=ChromeOS),
[Google-hosted Coral Beta recovery](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_coral_recovery_beta-channel_CoralMPKeys-v28.bin.zip)

| Artifact | SHA-256 |
| --- | --- |
| Google recovery ZIP | `975cf3180df5738297622e3dd4384a3918334ec31d261e9b8c711613d4bf3fe3` |
| Recovery disk image | `3cc537e9288513d5c74e0884b36123ea79f15ba7275543624796022130fd0fcc` |
| KERN-A partition | `8bc65dbf072320e7fa0f5059c8659dad8ed85499f0c5479ee5cfd2859bf5f25d` |
| Extracted KERN-A bzImage | `fdebd422de0be717a8a8885217a26501e0112ea392afde43c5d05a09f540ea0a` |
| Decompressed kernel ELF | `4ea84d0791fade9cc1aa8ecc8be6be5ec46a0b94a8aecb51195a8c3f4536bdfc` |
| ROOT-A partition | `0320b1d5a3d7d7f3818a9e94b010dd62db5c89f98de0f3dcdf77f479d9c4b0a7` |

Linux `5.10.262-26501-g1588f1800042` lists i915 and UDL as built-in. Its
original flags include `i915.modeset=1` and `drm.trace=0x106`. The
`8086:5A85` VGA-class i915 match uses wildcard subsystem fields in the
compiled PCI device table. Its 1,433-entry initramfs contains zero modules
and zero firmware files. ROOT-A has no `/lib/firmware/i915` directory. The
original ELF has a built-in firmware descriptor at file offset `0x199db00`
for `i915/bxt_dmc_ver1_07.bin` with 8,380 data bytes at `0x16e2b80`. The
payload SHA-256 is
`b4036e7698130c7a59637e543f6c614495c7076666104a2079d011f0923455f5`,
which matches the Coral Stable ROOT-A copy and the older Coral Beta
16883.10.0 built-in payload. The i915 metadata lists GuC and HuC firmware
names. The exact kernel source defaults GuC/HuC off on pre-Gen12 GPUs and
the original command line does not override that setting.
[i915 PCI match](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/1588f1800042/include/drm/i915_pciids.h),
[i915 GuC/HuC defaults](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/1588f1800042/drivers/gpu/drm/i915/gt/uc/intel_uc.c)

ROOT-A's `/usr/lib64/libgallium_dri.so` (SHA-256
`5dc1dc7abb5480588153935b7c4e9e9d48b3ffae3889800b5e77ad4e4717589b`)
exports `__driDriverGetExtensions_iris`. System `libEGL.so.1.0.0`
declares it as an ELF dependency. The bundled Mesa identifies itself as
`24.2.3 (git-303e956c22)`, whose Iris source maps `0x5a85` to the Apollo
Lake HD Graphics 500. The older Beta contains the same library. The Stable
image uses the separate `i965_dri.so` package.
[Matching Mesa Iris device table](https://chromium.googlesource.com/chromiumos/third_party/mesa/+/303e956c22/include/pci_ids/iris_pci_ids.h)

## Babymega hardware and firmware

Google maps ASUS Chromebook CX1100CNA to Coral Babymega. ASUS lists the
CX1100CNA/N3350 configuration, and Intel identifies that CPU's HD Graphics 500
device ID as `0x5A85`. The exact coreboot revision in the updater AP enables
Apollo Lake graphics at PCI function `00:02.0`. The i915 match accepts any
subsystem ID. The physical board's subsystem IDs and full PCI, power, and
display behavior still need evidence before promoting a complete profile.
[Google serving builds](https://chromiumdash.appspot.com/cros/fetch_serving_builds?deviceCategory=ChromeOS),
[ASUS model and CPU listing](https://www.asus.com/support/images/upload/file/20250515170209191_ASUSMalaysiaGreenCyclePrice2025.pdf#page=6),
[Intel N3350 specification](https://www.intel.com/content/www/us/en/products/sku/95598/intel-celeron-processor-n3350-2m-cache-up-to-2-40-ghz/specifications.html),
[Exact coreboot device tree](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/232f22c75d4748d0c20d21b317fb8e374064ab34/src/mainboard/google/reef/variants/coral/devicetree.cb#123)

The Beta updater selects `Google_Coral.10068.113.0` for Babymega. Its AP
SHA-256 is `3f30c8cc6598c5869defe464f66e2d47f2c537079a6f6ef01e20c6e899af3861`.
Its EC firmware is `coral_v1.1.7302-d2b56e247` with SHA-256
`66d629eb31f51895af8ec04283456baaa9db282c9c7d4a8e77bb8366ab42bb13`.
The AP contains matching copies of `vbt-babymega.bin` in COREBOOT,
FW_MAIN_A, and FW_MAIN_B. The 6,656-byte decoded VBT SHA-256 is
`6e195d78d9f5d609dbd37af91b2aa0a35bfce68618a4169ec926a236fc44ca1e`.
The declared VBT extent has a zero checksum. A host harness compiled from the
original i915 VBT parser accepted the VBT and rejected six malformed
controls. The native offline verifier also verified this Beta KERN-A recovery
signature with the Babymega and Santa AP GBB recovery keys. This establishes
signature verification under the supplied keys. Firmware execution and
platform enforcement remain unverified.
[Matching i915 VBT parser](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/1588f1800042/drivers/gpu/drm/i915/display/intel_bios.c)

The original Santa AP in this Beta is byte-identical to the AP audited from
Stable. Santa's physical GPU identity remains unresolved. The repository has
an identity-only PCI profile for Babymega. It exposes vendor/device
`8086:5A85` and base class `0x03` at `00:02.0`. The pinned
[i915 PCI ID source](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/1588f1800042/drivers/gpu/drm/i915/i915_pciids.h)
uses `INTEL_VGA_DEVICE`, whose class mask establishes only the base class; the
subclass, programming interface, revision, BAR geometry, command-register
behavior, and MMIO remain unsupported. The profile does not attach the VBT or
claim i915 driver initialization.

## Original guest PCI enumeration probe

A read-only probe used the original Beta 16883.23 KERN-B and ROOT-A from the
matching Coral image. The image SHA-256 was
`3cc537e9288513d5c74e0884b36123ea79f15ba7275543624796022130fd0fcc`; KERN-B's
extracted bzImage SHA-256 was
`12fa7f4f63c60bb185f28ae7e1525cea08fd160900e79394ecbbd67f4b7faa62`. The
original signed KERN-B command line and dm-verity table were retained, with
`%U` bound to KERN-A GUID `0f525d91-28f5-9149-8018-9639a426a715`; diagnostic
serial, `nokaslr`, `noapic`, and `pci=conf1` arguments were appended. The source
recovery image was attached with `--disk` only; no writable target or guest
files were used. The VMM was started with
`--babymega-i915-identity-probe --run-seconds 15`.

The guest's config reads reached the profile at BDF `00:02.0` in this order:

| Offset | Width | Result |
| --- | ---: | --- |
| `0x00` | 2 | vendor `0x8086` |
| `0x02` | 2 | device `0x5a85` |
| `0x0a` | 2 | explicit unsupported stop |

The third read requests the PCI subclass and base-class bytes together. The
current evidence establishes only the base-class byte at `0x0b`, not the
subclass at `0x0a`; the model therefore stopped during generic PCI resource
enumeration instead of fabricating the missing byte. This is not evidence that
the i915 driver's probe ran. The VM exited `1` at CPU RIP `0xffffffff81edd0fd`
before mounting ROOT-A or starting init; the log reports zero NVMe commands
and reads. DMI still identifies the virtual system as Gumboz. Log
`logs/babymega-16883.23-i915-identity-guest.log` SHA-256:
`75a2dd0ca3a93fb091a69738f2ca7408828c9f6db6f00b2677e15dae6d5ecd44`.

The next dependency is authoritative or matching-hardware evidence for the
Babymega PCI subclass/reset value and subsequent resource geometry. Until
then, the unsupported stop remains. The exact Babymega AP/KERN-A signature
pairing is now covered by
[`test_recovery_kernel_verifier.py`](../tests/test_recovery_kernel_verifier.py)
and the native Windows regression suite. It remains an offline signature
check, not firmware-executed Verified Boot or a normal-mode guest boot.
