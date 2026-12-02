# Original-board graphics inventory

This read-only graphics inventory covers the four profiles in the table. It
does not copy libraries, modify ROOT-A, or promote a board profile. The
renderer-tree audit and i915 packaging audit were rerun on 2026-12-01. On
2026-12-02, six additional recovery images became available locally and their
AP/EC firmware was extracted separately; their recovery hashes and firmware
extraction results are recorded in
[the firmware extraction inventory](recovery-firmware-extraction.md). The new
images were scanned on 2026-12-02 and are summarized below. The raw JSON
inventories record ROOT-A library paths and `DT_NEEDED` entries.

## Locally available images

| Board/profile | Recovery image SHA-256 | KERN-A extracted kernel SHA-256 | GPU configuration evidence | ROOT-A renderer | Early frecon DRM | Status |
| --- | --- | --- | --- | --- | --- | --- |
| Eve / KBL | `3931aa759548795818b08498946c16e5467be21ca98b83d4c3104beb15c8bb78` | `fe891b3686ddfdafdf883a67a6337ac979a239f3682681f5a8abca2c16f54b0d` | `i915.modeset=1`; virtual KBL profile `8086:591e` | `iris_dri.so`; Chrome's VirtIO EGL/Mesa dependency is missing | No: frecon starts before the modular VirtIO GPU driver | Working VirtIO scanout/console only |
| Hatch / CML | `c7e35c901f70eee78ac5b05e8c2ab5238ad39d41d70a8524577dc21f285f3952` | `443325cd49985b0eb7bff3b40f3b551dbdab923e19a6168b13247b5c48efeb66` | `i915.modeset=1`; CML profile `8086:9b41` | `libgallium_dri.so` with Iris export | Not established by the local initramfs audit | i915 path stops at documented `SKL_DFSM` boundary |
| Link / Ivy Bridge | `577740062673923b63e03558171863ef8c17ea4194dd69f835a54126c8f48571` | `73b536f5c0ef2ea51876d7b3df3321726e3ae7b0915886de5fe062e0c4940ab3` | `i915.modeset=1`; Link profile `8086:0106` | `i965_dri.so` | Not established by the local initramfs audit | Software-CPU/MSR path blocked before storage/DRM |
| Zork / Gumboz | `08fd74a0f6a096f1aea8d488efd023b51335afd59b22bf3931aeaeef17878968` | `401573a00be76317723ad5135b29d2fece6292dffc71b0e96a934f81504164d3` | AMDGPU parameters; board IDs `1002:15d8`/`1002:15dd` remain evidence-dependent | `radeonsi_dri.so`; VirtIO renderer not established | Not established; AMDGPU STRAP0 remains blocked | Serial login only |

The Link kernel release is `3.8.11`; the other three are from the 6.6.143
family. The ROOT-A audit found no `swiftshader`, `swrast`, `llvmpipe`, or
`lavapipe` payloads. Eve, Hatch, and Zork contain `libvirglrenderer`, but that
host-side renderer library is not the guest Mesa DRI stack required by Chrome.

## Six additional recovery images scanned on 2026-12-02

The recovery ZIPs were unpacked into a temporary directory and scanned without
changing guest images. The KERN-A `modules.builtin` data establishes that the
listed GPU driver is built into each kernel. The extracted initramfs archives
contain no separate GPU `.ko` modules for these images. A built-in driver can
probe before `frecon`; this static scan does not prove successful device probe
or display ownership.

| Board | Recovery image SHA-256 | KERN-A SHA-256 | Built-in GPU driver | ROOT-A DRI renderer |
| --- | --- | --- | --- | --- |
| Brya | `45268d820dfdb023ef8c68665c80ecdc4e09a200ed6e376f7344a6f74143f143` | `aaaf9b6c54678976017088bc386529529bd536a359c9ce9189558d8ff62d002d` | i915 | No `*/dri/*.so` found |
| Volteer | `ae829853114d74aea10ba1c2b4d3ba986de9d86ae6f1642ff9298cb40b559116` | `089df8b6e5d20a24ebf0a1c4da670eb8ea89ee7113c6b3fb8fbe81d82b32e17f` | i915 | No `*/dri/*.so` found |
| Dedede | `5ed1264b209a658cdb262a752a4955fa307f50e3a9ee668084b3b9b6a2837332` | `8f7038059b174faae9b966476da970d8970511b327e041167e548ccd7c38018b` | i915 | No `*/dri/*.so` found |
| Nissa | `ed53ab3af8ab30aff10a124df43eb101f8712e6fc54cd540de3619f8d151e468` | `8c28f0d7e2ef53e8d84cf254103251bd51d0ab119ce1e569c1fe576d598b82be` | i915 | No `*/dri/*.so` found |
| Octopus | `0b52a88604751f21af3940218a7ffe3aec150698b017e284d91e5456fa986d59` | `bc8d2529a6a4379e8264818890c03bb3b51f0f2b397cc9939b666bab6f4ec2f6` | i915 | No `*/dri/*.so` found |
| Grunt | `c2d4b2792488300cec8ebcc7f9ab19bed26103fb11c7d59dc61cac190f9940af` | `c1bc41e6c3ded10bf62b470dfa31d15192d25a76ffe570f60a5cbf9a2ee3a0f6` | AMDGPU | `/usr/lib64/dri/radeonsi_dri.so` |

Grunt is the only one of these six with a Mesa DRI driver file. The scanner
recorded its direct `DT_NEEDED` entries, but this pass did not resolve the full
shared-library closure or `RPATH`/`RUNPATH`. Its built-in AMDGPU metadata
advertises Stoney firmware names, but ROOT-A has no
`/lib/firmware/amdgpu/` files and the initramfs scan found no GPU firmware.
The static scan did not establish that firmware payloads are embedded in
KERN-A. The original Grunt guest also remains stopped at the documented Stoney
fuse access; the recovered `1002:98e0` ROM does not establish the guest's
`1002:98e4` identity, fuse value, or firmware-loading behavior.

The five i915 images have common EGL/GBM and `libvirglrenderer` files, but no
Mesa Gallium DRI driver was found in ROOT-A. All five do contain
`/usr/lib64/libvulkan_intel.so` and an Intel Vulkan ICD JSON pointing to that
library. Chrome's bundled `libGLESv2.so` also contains ANGLE Vulkan backend
code. These files make a native Vulkan renderer path plausible without
`iris_dri.so`, but this scan does not establish that original Chrome selects
Vulkan, that the ANV dependency closure is complete, or that the guest i915
device initializes. No SwiftShader, llvmpipe, or lavapipe fallback was found in
these ROOT-A trees.

## Atlas / Pixelbook Go candidate scan on 2026-12-02

The Google-hosted Atlas recovery ZIP listed by the [cros.download Atlas
catalog](https://cros.download/recovery/atlas) was scanned read-only. Its ZIP
SHA-256 is `1e532bb8f41f74b84549bd745cd3f150d0a254392460c2f8ff987eefc73e21c2`;
the unpacked recovery image SHA-256 is
`2cd02ebbfb1588d786684448cd34e6b0ca34cac6719a20b1c9cf9651985becdb`. KERN-A
kernel SHA-256 is
`0588b20301a20bac53438334c58d2500470ff860c2fa9e57a570d514a888c01d`; its
release is `5.10.257-26435-gd321309e1817`.

The image's `modules.builtin` includes i915, while the embedded initramfs has
no separate GPU module. ROOT-A includes `/usr/lib64/libvulkan_intel.so` and
`/usr/share/vulkan/icd.d/intel_icd.x86_64.json`, whose `library_path` points to
that driver. The library contains ANV identifiers. ROOT-A has no
`iris_dri.so`, while Chrome's `/opt/google/chrome/libGLESv2.so` contains ANGLE
Vulkan backend code. `/etc/chrome_dev.conf` is comments only and
`/etc/init/ui.conf` contains no explicit Vulkan/ANGLE selection; that does not
establish the final Chrome command line, since session_manager and build
defaults may add flags.

This is a promising userspace packaging lead, not a validated graphics target.
The scan did not resolve the full Vulkan shared-library closure or the active
Chrome backend, and no Atlas guest boot, i915 initialization, `/dev/dri`, or
desktop result was produced. The kernel GPU-config auditor also failed while
decoding Atlas's embedded vmlinux payload; the independent initramfs scan and
direct `modules.builtin` read succeeded. Detailed raw inventories are in the
ignored `logs/atlas-graphics-inventory-20261202.json` and
`logs/atlas-initramfs-inventory-20261202.json`.

Reproduce the scans from temporary unpacked `.bin` files with
`tools/inventory_online_graphics.py` and
`tools/inventory_online_initramfs.py`. The detailed, ignored results are
`logs/online-graphics-inventory-20261202.json`,
`logs/online-initramfs-inventory-20261202.json`, and the per-board
`logs/*-kernel-gpu-config-20261202.json` files. Firmware and ROM hashes are in
[the recovery firmware inventory](recovery-firmware-extraction.md).

## Evidence boundary

The six additional images provide built-in GPU drivers, with either a Vulkan
userspace route (Intel profiles) or `radeonsi_dri.so` (Grunt), but none has yet
demonstrated original guest GPU initialization. Atlas is a new Vulkan-path
candidate whose exact Chrome backend selection and guest integration are
unverified. Grunt remains blocked on firmware and hardware identity. Eve
remains the only profile with demonstrated original VirtIO scanout and input
integration, but its Chrome renderer dependency is still missing. No guest
files were copied between boards.
