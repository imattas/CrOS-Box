# Online original-board graphics inventory

This inventory covers six official recovery images downloaded from the ChromeOS recovery endpoint on 2026-12-01. The scan is read-only: it validates GPT copies, hashes the image/KERN-A/ROOT-A, extracts the original kernel command line, and walks ROOT-A for GPU modules and renderer libraries. No guest file was changed and no library was copied between boards.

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

The preserved command line contains `drm.trace=0x106` and `i915.modeset=1`, but no `nomodeset`. The latter is an unusual cross-profile argument and is not evidence of an AMD display configuration. ROOT-A contains legacy `/lib/firmware/radeon/*` files but no `/lib/firmware/amdgpu/*` paths, and the embedded initramfs contains no GPU firmware. Therefore the driver is built in, but the required modern AMDGPU firmware availability is not established. Grunt remains a separate AMD profile and is not yet eligible for unchanged-guest boot.

## Grunt firmware-source audit

The extracted Grunt kernel contains no `CONFIG_EXTRA_FIRMWARE`, `CONFIG_EXTRA_FIRMWARE_DIR`, `amdgpu/`, or `radeon/` embedded-firmware marker. The initramfs contains no firmware paths. ROOT-A contains only legacy `/lib/firmware/radeon/*` files; no `amdgpu` directory or alternate early firmware path was found. This is consistent with an older Radeon firmware layout, not proof that modern AMDGPU firmware can initialize the target device.

The inventory ranking requires all three gates together: (1) built-in or early GPU driver, (2) matching firmware at initialization time, and (3) a matching ROOT-A renderer stack. Grunt currently satisfies gate 1 and has a promising renderer stack, but fails gate 2. No scanned board satisfies all three gates.
