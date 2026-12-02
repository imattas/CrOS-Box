# Online original-board graphics inventory

This inventory covers six official recovery images downloaded from the ChromeOS recovery endpoint on 2026-12-01, plus a read-only Atlas candidate scan performed on 2026-12-02. The scans validate image and kernel hashes and inspect ROOT-A/initramfs GPU and renderer contents. No guest file was changed and no library was copied between boards.

## Results

| Board/image | Image SHA-256 | KERN-A SHA-256 | GPU command-line evidence | ROOT-A GPU module evidence | Renderer evidence | Early frecon DRM |
|---|---|---|---|---|---|---|
| Brya 16836.32.0 | `45268d820dfdb023ef8c68665c80ecdc4e09a200ed6e376f7344a6f74143f143` | `aaaf9b6c54678976017088bc386529529bd536a359c9ce9189558d8ff62d002d` | `i915.modeset=1`, GuC/DC/PSR | only `evdi.ko.gz` found by path scan | Mesa EGL/GBM, `libvulkan_intel.so`; no DRI `.so` found | No i915/DRM module in initramfs |
| Volteer 16836.33.0 | `ae829853114d74aea10ba1b2c4d3ba986de9d86ae6f1642ff9298cb40b559116` | `089df8b6e5d20a24ebf0a1c4da670eb8ea89ee7113c6b3fb8fbe81d82b32e17f` | `i915.modeset=1`, GuC/PSR | no matching module path found | Mesa EGL/GBM, `libvulkan_intel.so`; no DRI `.so` found | No i915/DRM module in initramfs |
| Dedede 16868.24.0 | `5ed1264b209a658cdb262a752a4955fa307f50e3a9ee668084b3b9b6a2837332` | `8f7038059b174faae9b966476da970d8970511b327e041167e548ccd7c38018b` | `i915.modeset=1`, GuC | only `evdi.ko.gz` found by path scan | Mesa EGL/GBM, `libvulkan_intel.so`; no DRI `.so` found | Not proven; initramfs scan remains separate |
| Nissa 16868.24.0 | `ed53ab3af8ab30aff10a124df43eb101f8712e6fc54cd540de3619f8d151e468` | `8c28f0d7e2ef53e8d84cf254103251bd51d0ab119ce1e569c1fe576d598b82be` | `i915.modeset=1`, GuC | only `evdi.ko.gz` found by path scan | Mesa EGL/GBM, `libvulkan_intel.so`; no DRI `.so` found | Not proven; initramfs scan remains separate |
| Octopus 16868.24.0 | `0b52a88604751f21af3940218a7ffe3aec150698b017e284d91e5456fa986d59` | `bc8d2529a6a4379e8264818890c03bb3b51f0f2b397cc9939b666bab6f4ec2f6` | `i915.modeset=1` | only `evdi.ko.gz` found by path scan | Mesa EGL/GBM, `libvulkan_intel.so`; no DRI `.so` found | Not proven; initramfs scan remains separate |
| Grunt 16883.10.0 (beta) | `c2d4b2792488300cec8ebcc7f9ab19bed26103fb11c7d59dc61cac190f9940af` | `c1bc41e6c3ded10bf62b470dfa31d15192d25a76ffe570f60a5cbf9a2ee3a0f6` | `i915.modeset=1` | only `evdi.ko.gz` found by path scan | `radeonsi_dri.so`, Mesa EGL/GBM, `libvulkan_radeon.so` | Not proven; initramfs scan remains separate |

The command-line tokens establish intended driver configuration, not that the driver is built into the kernel or available before `frecon`. The embedded-initramfs audit is now complete for the two priority candidates: Brya archive SHA-256 `13aaa021a60e6e46d3ac38e3e330ada3d34544459e73511405ae66bf45a7167d`, 4,847 entries; Volteer archive SHA-256 `977fa1edad2b1dc98be3e468af30601aab76dd8108c5ec953d3f3ad8a4cbf354`, 4,837 entries. Neither archive contains an `i915`, `drm`, or `virtio_gpu` module path. Therefore early-initramfs DRM is not demonstrated for either candidate.

The DT_NEEDED scan found `libvulkan_intel.so` and Mesa EGL/GBM/DRM dependencies in both ROOT-A files, but no packaged Intel DRI `.so` renderer. Chrome's `libGLESv2.so` depends on `libgbm.so.1` and `libdrm.so.2`; this does not establish a complete hardware renderer closure. No board is promoted or boot-tested on this evidence.

## Selection decision

No downloaded board is promoted to a new VM profile yet. The Intel images have promising i915 command lines and Intel Vulkan loader libraries, but this scan did not find a complete matching DRI renderer library in ROOT-A and did not yet establish early-initramfs DRM. Grunt has a complete Radeon DRI/loader pair, but it is an AMD profile and its image is beta-channel; it is not evidence for Intel/i915 compatibility.

The next evidence-gated step is to inspect the embedded initramfs and the exact Chrome renderer dependency closure for the strongest candidate (Volteer or Brya), then run the unchanged guest only if both the early DRM path and userspace renderer stack are present.

## Second-pass candidates

The same audit was run for the remaining downloaded images:

| Board/image | Image SHA-256 | KERN-A SHA-256 | Initramfs | ROOT-A renderer result | Decision |
|---|---|---|---|---|---|
| Dedede 16868.24.0 | `5ed1264b209a658cdb262a752a4955fa307f50e3a9ee668084b3b9b6a2837332` | `8f7038059b174faae9b966476da970d8970511b327e041167e548ccd7c38018b` | 4,876 entries; no GPU modules | Intel Vulkan/EGL/GBM, no Intel DRI `.so` | Not promoted |
| Nissa 16868.24.0 | `ed53ab3af8ab30aff10a124df43eb101f8712e6fc54cd540de3619f8d151e468` | `8c28f0d7e2ef53e8d84cf254103251bd51d0ab119ce1e569c1fe576d598b82be` | 4,929 entries; no GPU modules | Intel Vulkan/EGL/GBM, no Intel DRI `.so` | Not promoted |
| Octopus 16868.24.0 | `0b52a88604751f21af3940218a7ffe3aec150698b017e284d91e5456fa986d59` | `bc8d2529a6a4379e8264818890c03bb3b51f0f2b397cc9939b666bab6f4ec2f6` | 1,461 entries; no GPU modules | Intel Vulkan/EGL/GBM, no Intel DRI `.so` | Not promoted |
| Grunt 16883.10.0 beta | `c2d4b2792488300cec8ebcc7f9ab19bed26103fb11c7d59dc61cac190f9940af` | `c1bc41e6c3ded10bf62b470dfa31d15192d25a76ffe570f60a5cbf9a2ee3a0f6` | 1,426 entries; no GPU modules | `radeonsi_dri.so` with matching Radeon Vulkan loader and AMDGPU/DRM dependencies | Separate AMD candidate; not Gumboz-equivalent |

Grunt is the only newly scanned image with a complete-looking ROOT-A Radeon renderer closure. Its initramfs still has no AMDGPU/DRM module path, so early `frecon` DRM is not proven. It must remain an independent Grunt profile with its own PCI identity, firmware, and GPU contract; no Gumboz values are reused.

## Grunt kernel configuration audit

The Grunt KERN-A does not expose a textual `.config`/IKCONFIG blob, so the exact `CONFIG_*` lines cannot be quoted. Its ROOT-A `modules.builtin` is authoritative for the built-in/module distinction, however, and contains:

- `kernel/drivers/gpu/drm/amd/amdgpu/amdgpu.ko` — equivalent to `CONFIG_DRM_AMDGPU=y`, not `=m`.
- `kernel/drivers/gpu/drm/drm_kms_helper.ko` and `kernel/drivers/gpu/drm/drm.ko` — DRM core/helper built in.
- No `drivers/gpu/drm/radeon/radeon.ko` entry — separate Radeon legacy driver is not shown as built in.
- `kernel/drivers/base/firmware_loader/firmware_class.ko` — firmware loading support is built in.

The preserved command line contains `drm.trace=0x106` and `i915.modeset=1`, but no `nomodeset`. The latter is an unusual cross-profile argument and is not evidence of an AMD display configuration. ROOT-A contains legacy `/lib/firmware/radeon/*` files, while the matching Stoney AMDGPU firmware is embedded in the decompressed kernel ELF. Grunt remains a separate AMD profile and is not yet guest-validated.

## Grunt firmware-source audit

The extracted compressed kernel has no visible config marker, but after decompression its vmlinux contains the built-in Stoney firmware records. The eight records are byte-for-byte identical to the public ChromiumOS `linux-firmware` Stoney files: `stoney_sdma` (10,624 bytes), `stoney_rlc` (17,236), `stoney_ce` (8,832), `stoney_me` (17,024), `stoney_mec` (262,784), `stoney_pfp` (17,024), `stoney_uvd` (271,168), and `stoney_vce` (166,816). Their extracted SHA-256 values are recorded by `tools/extract_builtin_firmware.py` and match the reference files exactly. The initramfs has no firmware paths, and ROOT-A's legacy Radeon directory is not the active path; the kernel's embedded records satisfy the early-firmware requirement for Stoney.

Embedded payload hashes: SDMA `c23d03726ffdfb1fe253cfbfe36ab82ce5e69bede0d6c4157de71edb967a5fbb`; RLC `e5a5fabfa744d7883bb35bf13ecaedb44ebc2744b36025afdb19633c622a9e8d`; CE `12851271a6f2b9849713094c5e9a460c04f51dca7379ad3fc6249e200d04cf82`; ME `9e62d450cb95720774633460d2d6d36fc0f65fb6e419d37760667b06d7e28e37`; MEC `326a75ac7c5ec6b0ae6a0b838646c5abc89a705709017bd64d6ed85f26836bf7`; PFP `eb961e27baad2b245342a4104c2e23be85a1f8120c67fe57b4efa9ca83806fd4`; UVD `949922472553519df1fe3d4bc84281e95d4acf76c0bb5a4c875247626b43d1cf`; VCE `e763aa4f281bc7b2f8b435bb95601e691cc1a7737c10aaa27e59a9b15e94cfdb`.

The inventory ranking requires all three gates together: (1) built-in or early GPU driver, (2) matching firmware at initialization time, and (3) a matching ROOT-A renderer stack. Grunt now satisfies gates 1 and 2 for the documented Stoney profile and has a promising Radeon renderer stack. It is still not guest-validated: the next gate is a separate Grunt PCI/device profile using PCI `1002:98e4`, not the Gumboz/Raven `1002:15d8` model.

## Atlas / Pixelbook Go follow-up

The Atlas recovery ZIP is the Google-hosted `chromeos_16765.38.0_atlas_recovery_beta-channel_AtlasMPKeys-v10.bin.zip` listed by [cros.download](https://cros.download/recovery/atlas). Its ZIP SHA-256 is `1e532bb8f41f74b84549bd745cd3f150d0a254392460c2f8ff987eefc73e21c2`; the unpacked recovery image SHA-256 is `2cd02ebbfb1588d786684448cd34e6b0ca34cac6719a20b1c9cf9651985becdb`.

The KERN-A `modules.builtin` includes i915 and the embedded initramfs has no separate GPU module. ROOT-A contains `libvulkan_intel.so` and a matching Intel Vulkan ICD JSON; Chrome's bundled `libGLESv2.so` contains ANGLE Vulkan backend code. No `iris_dri.so` was found. This is a possible Vulkan renderer path, but the full shared-library closure, active Chrome backend selection, i915 initialization, and actual rendering have not been verified. The kernel GPU-config auditor failed on Atlas's embedded vmlinux payload, so the built-in-driver claim here is specifically based on the direct `modules.builtin` inspection and independent initramfs scan.

Atlas is therefore a packaging candidate, not a promoted or guest-validated profile. Its image hashes and detailed scan limits are recorded in the [local original-board graphics inventory](original-board-graphics-inventory.md#atlas--pixelbook-go-candidate-scan-on-2026-12-02). No original Atlas guest run, `/dev/dri` result, or graphical-login result is claimed.

The first Stoney implementation is now present in `devices/amdgpu/amd_stoney_pci.c` and `amd_stoney_nbio.c`. It publishes the independently observed PCI identity and BAR0/BAR2/BAR4/BAR5 geometry, command-memory gating, and range checks. Enabled BAR2 accesses route to the source-backed NBIO v6.1 subset (memory-size, framebuffer enables, interrupt control, and SDMA0/SDMA1/IH doorbell ranges). It deliberately does not route Stoney STRAP0, display, reset, or engine MMIO through the Raven model; those accesses remain unsupported until Stoney-specific semantics are sourced.
