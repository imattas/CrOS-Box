# Active milestone: original ChromeOS graphical login under WHP

The active development target is the original installed Google kernel and verified
root filesystem reaching the original graphical login through a compatible
DRM/KMS device on native Windows WHP. Guest binaries, modules, root contents and
GPU firmware remain unmodified. This milestone has not been achieved.

## Cross-profile checkpoint (2026-12-03)

Google announced Stable ChromeOS `16868.37.0` on December 2, 2026. Google's
recovery catalog (`recovery2.json`) lists Zork Beta `16883.23.0` and Zork Stable
`16868.29.0`; direct Google recovery URLs checked for Zork `.30.0` through
`.37.0` returned 404 for Stable-channel Zork files. The newer Beta image is
the newest Zork recovery build listed in that catalog
([Google recovery catalog](https://dl.google.com/dl/edgedl/chromeos/recovery/recovery2.json)); its official download URL returns HTTP 200. While `16868.37.0` is the newest announced Stable OS rollout
for most devices, it is not listed there for Zork. The downloaded
Zork Beta `16883.23.0` recovery ZIP has SHA-256
`692edcdd506a89729ecb24e0edc2e4412080f0b37ffd7c72ad10576ed079deb8`; its raw
image SHA-256 is `711a5ab6d7aa936294b8f24a4e4d0072c2d2f654bc3510cef036e6e8b0ad9aec`
and extracted kernel SHA-256 is
`fa5fc08dede423a1f0f0539c5a4b11d13b920387467ba1c2ccd2e0680ea99c83`
([official Beta ZIP](https://dl.google.com/dl/edgedl/chromeos/recovery/chromeos_16883.23.0_zork_recovery_beta-channel_ZorkMPKeys-v15.bin.zip)). Its
initramfs has 4,837 entries and no GPU modules or firmware. ROOT-A has built-in
AMDGPU/UDL metadata and Radeon/virglrenderer/minigbm libraries, but no VirtIO
GPU driver evidence. A separate 64 GiB sparse install target
(`images/cros-box-zork-16883.23-beta-install.img`) was created with the original
installer; installed kernel/root partitions match the source. A normal original
`/sbin/init` boot reached `localhost login:`, with the UI process exiting status
2 repeatedly and no graphical login. Installed KERN-A/B hashes are
`8486974cac61c3d6a4b12b097a36bc964b973a42a88e7d8caca5046d4fd0817e`; installed
ROOT-A/B hashes are `cd09c5d9c642bf1692f643c8ef2b7801f82e5718f77a35cbadf2090889724b49`.
The install log SHA-256 is
`c112584bcbbad0e3fcade9cc7607b3fbb9e5e7fa6a56ef06c77e0ae885b52a659`; the
90-second serial boot log `logs/zork-16883.23-beta-normal-init.log` SHA-256 is
`9e6ec28be6908d6e943e7e9aa941117017dfba0ce21ec368ec943972fc51be52`. The locally
verified Stable `.29.0` image has SHA-256
`7e1f143edf17106beaef7ce68c22aca5eb4f88db4f88d809eb19001ecfc59510`. Its
package inventory shows built-in AMDGPU metadata, Mesa/Radeon renderer files
and `libvirglrenderer`, but no VirtIO GPU driver in the kernel or initramfs.
A fresh isolated `.29.0` install passed GPT/partition and dm-verity checks and
booted original `/sbin/init` to the serial login prompt; the ChromeOS UI process
then exited with status 2, so this is not a desktop result. [Google Stable release](https://chromereleases.googleblog.com/2026/12/stable-channel-update-for-chromeos.html),
[Zork recovery listing](https://cros.download/recovery/zork).

These Zork runs are direct-kernel boots. They reach original `/sbin/init` with
ChromeOS root dm-verity enabled, but bypass Depthcharge and therefore do not
demonstrate firmware Verified Boot, kernel signature selection, rollback state,
or a non-developer-mode transition. Supplying `cros_secure` on the kernel
command line is not evidence that those firmware checks ran. Both logs report
`frecon: No suitable drm driver found` and a headless startup, followed by the
UI process exiting with status 2. The Beta boot also reports no encrypted-state
NVRAM area; the storage format/mount path runs without that firmware-provided
area. No Google sign-in attempt or successful login UI has been demonstrated.
The exact logs are `logs/zork-16883.23-beta-normal-init.log` and
`logs/zork-16868.29-stable-normal-init.log`.

### Latest Zork kernel GPU configuration audit (2026-12-06)

The refreshed Google recovery catalog still selects Zork Beta `16883.23.0`;
the newer Dev recovery found in this scan is Reven `16893.0.0`, a ChromeOS Flex
image. The full board-by-board result is recorded in
[`all-board-coverage.md`](all-board-coverage.md). The Zork Beta recovery image
hash is `711a5ab6d7aa936294b8f24a4e4d0072c2d2f654bc3510cef036e6e8b0ad9aec`.

I fixed `tools/audit_kernel_gpu_config.py` to decode the Linux x86 XZ payload
from its boot-protocol offset and accept only an exact XZ stream or the observed
four-byte trailer matching the decoded ELF length. The tool now reads the
matching ROOT-A `configs.ko` record and distinguishes kernel firmware request
strings from files and build configuration. Its current audit records ROOT-A
kernel config SHA-256
`29b364fdc118f273a4c8e304ec52b148872855b3d168b31bb07077762530f109`,
`CONFIG_DRM_AMDGPU=y`, and `CONFIG_EXTRA_FIRMWARE` entries for Picasso, Raven,
and Raven2 firmware. Of 26 family-specific firmware request strings found in
the decompressed kernel ELF, 24 are listed in that build config; the two
Stoney UVD/VCE strings are not. The config is evidence of the kernel build
setting, not a byte-for-byte audit of firmware payloads or proof that a guest
GPU loaded them. This finding applies to this Zork image only and does not
resolve which physical GPU profile is correct.

The latest image still has no demonstrated AMDGPU probe, `/dev/dri`, or
graphical login under CrOS-Box. Preserve the explicit stop at NBIO STRAP0
`0xD10034BC`; the newly confirmed firmware build configuration does not
establish the strap value, VRAM mapping, or later initialization state.

The strongest recent display result is on original Nautilus: normal `/sbin/init`
attaches the synthetic VirtIO PCI function but frecon starts headless because
the stock `virtio_gpu` module is not in the initramfs and the early udev replay
filters the spec-correct PCI display class. A diagnostic-shell `modprobe` of
the original module followed by original frecon produces captured 1024x768
text scanout. This is guest display integration after manual module loading;
normal frecon autoload, Chrome rendering, login, and non-developer boot remain
unproven. See [Nautilus guest integration](nautilus-guest-integration.md).

The Coral/Santa image audit found built-in i915 metadata, BXT firmware files,
and an `i965_dri.so` renderer in original ROOT-A, but no GPU module or firmware
in the embedded initramfs. The exact Santa GPU PCI identity is still unresolved,
so no Coral guest boot or board profile is claimed. See
[Coral/Santa evidence](coral-santa-i915-candidate.md).

An opt-in Link AHCI runtime profile now exposes the published `00:1f.2`
`8086:1e03` function to synthetic WHP guests and reads a virtual disk through
bounded DMA. Link's original kernel still has its independent CPU/MSR blocker,
and board interrupt/reset handling remains incomplete. This has not advanced
original Link storage discovery. See the [Link AHCI contract](link-ahci-boot-contract.md).

The host-side vboot selector can now persist trial-slot state in a private,
source-hash-bound disk copy. This is diagnostic GPT policy behavior; it does
not execute original firmware or establish Verified Boot. The Gumboz ASF01
firmware stop remains unchanged. Its signed normal-mode selection test now also
covers the installed KERN-A from the latest available Zork Beta image; the
scope and remaining firmware-execution dependency are recorded in the
[Zork latest-image vboot note](zork-vboot-latest-image.md).

Earlier on 2026-11-20 the user selected **Intel i915** as the graphics development
direction. The [i915 milestone](i915-milestone.md) records the Link/Ivy Bridge
target, fresh original-image compatibility evidence and its independent CPU
limitations. Gumboz remains the working serial-login baseline; historical AMD
graphics evidence below is retained, not promoted into an Intel implementation.

The subsequent user-selected route is **VirtIO GPU on original Eve ChromeOS**.
The [Windows presenter](windows-scanout.md) now displays original modetest color
bars through the unmodified driver. This remains a diagnostic boot; graphical
login is not achieved. Intel work below is retained as a separate track.

The [cursor presenter](virtio-cursor-display.md) additionally shows Eve's original
modetest cursor moving and blending over those color bars through cursorq.
This is original-driver display integration, not host mouse input or a fix for
Chrome's renderer dependency.

The [explicit Eve-userspace profile](eve-userspace-profile.md) now derives RO
firmware identity from the attached original AP ROM while retaining a CrOS-Box
running FWID and virtual platform identity. Original configuration selection
works, and original init automatically loads VirtIO GPU with 2 GiB RAM and the
documented ACPI PM clock parameter. Normal graphical output remains black;
this does not establish a completed installation or graphical login.

The [live UI diagnostic](eve-ui-rendering.md) now confirms Chrome authenticating
the VirtIO DRM device, then failing to load the Mesa modules required by its
chosen EGL path. Explicit SwANGLE invocation also fails Vulkan initialization.
Original driver availability and diagnostic scanout do not establish a usable
Chrome renderer; that userspace dependency must be resolved before claiming a
VirtIO route to graphical login.

The opt-in [PS/2 keyboard](ps2-keyboard.md) now provides original Eve atkbd/evdev
input integration from synthetic Windows key messages, including focus-loss
release. This independent input capability does not resolve the renderer or
establish a functioning graphical login.

The opt-in [generic PS/2 mouse](ps2-mouse.md) adds original Eve psmouse/evdev
integration through AUX and IRQ12. Windows movement and button state reach the
original input driver; this does not resolve Chrome's rendering dependency.

## Work classification

| Category | Current scope | Evidence required to change status |
| --- | --- | --- |
| Demonstrated | Original installed Gumboz kernel, dm-verity, TPM initialization and serial login under WHP | Preserve installed-boot and persistent-state regression gates |
| Evidence blocked | Exact Gumboz GPU identity/raw NBIO strap; unresolved firmware-register semantics | Matching-board observations or applicable authoritative documentation |
| Implementation incomplete | Complete GPU memory access, translation/DMA integration, display, rendering and remaining platform behavior | Component tests followed by original-driver integration and observable functional output |
| Not achieved | Original graphical login and authentic firmware-to-kernel boot | End-to-end execution through their separate acceptance gates |

Do not classify all unfinished GPU memory work as a lack of documentation.
Parts have source-backed component implementations; the complete behavior and
integration remain unfinished. Specific unknown contracts must be identified
individually. Conversely, obtaining STRAP0 does not implement VRAM, rendering,
display, interrupts or a desktop.

The [hardware evidence intake requirements](gumboz-evidence-intake.md) describe
the missing input. Further ROM analysis should be driven by a new source or
concrete unresolved implementation question, not repeated as a substitute for
that input. Link software-CPU research is a separate execution dependency for
the newly selected Intel graphics target.

Original Gumboz firmware remains independently blocked at the unsupported byte
write to ASF `0xFED80901`. Keep all three `test_firmware_cpu.py` tests. Neither a
desktop through the diagnostic loader nor a larger interpreted instruction count
demonstrates an original firmware stage transition or integrated Verified Boot.

## Baseline refreshed on 2026-11-18

`python tools/probe_installed_services.py` completed successfully using the
recorded installed boot configuration and persistent TPM. The serial command
completion marker is present. Chrome still reports `Failed to open primary
graphics device.` This baseline boots without the experimental GPU.

The subsequent opt-in `--gpu-probe` attaches a partial AMD PCI device. Google's
original driver enters Raven initialization and maps BAR5, then stops explicitly
at the unresolved NBIO strap read at `0xD10034BC`, before root mounting. It has
not registered a usable DRM device. See the [probe evidence](graphics-discovery.md)
and `test_gpu_probe_guest.py`; the successful serial-login baseline and this
early GPU-probe run are separate observations.

Evidence: `logs/installed-service-probe-command.json` and
`logs/installed-service-probe.log`. These are mutable run artifacts; the existing
[graphics investigation](graphics-discovery.md) records image/library hashes and
the original failure. Other service failures may remain after graphics works.

## Gumboz approach and first dependency

Continue toward an AMDGPU-compatible device model, using the original driver's
published source and the recovered ATOM ROMs. The stock inventory contains AMDGPU
and Radeon userspace rendering libraries. It establishes neither a VirtIO GPU
driver nor a usable primary-rendering fallback through udl/evdi. A generic
framebuffer alone does not satisfy this target. GPU passthrough is not an
implemented or verified capability of this WHP backend.

Before promoting the diagnostic GPU to a supported profile, establish one coherent PCI identity, revision, SoC register
profile and ROM/display topology. The two bundled ROMs are not proof of which GPU
the selected Gumboz SKU contains. Preserve `selected_board_gpu` as unset until
published evidence supports that pairing. Do not use a conveniently chosen
revision to avoid driver initialization work.

## Published driver contract traced so far

Source revision: `f1167629f209` in ChromiumOS third_party/kernel, matching the
installed kernel's commit suffix. This is source correlation, not a reproduced
source-to-binary build. Source URLs below are immutable revision paths.

* [amdgpu_drv.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_drv.c):
  PCI IDs `1002:15dd` and `1002:15d8` both select `CHIP_RAVEN | AMD_IS_APU`.
  `amdgpu_pci_probe` enables the PCI device and calls `amdgpu_driver_load_kms`
  before `drm_dev_register`. Advertising an ID cannot by itself produce a
  successfully initialized DRM device.
* [amdgpu_device.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_device.c):
  Raven enters the register mapping branch using PCI BAR5. Initialization then
  performs hardware virtualization detection and IP early initialization; the
  later IP initialization must also succeed. The existing BIOS investigation
  separately establishes a BAR0 VRAM BIOS-copy path. BAR0 and BAR5 serve different
  contracts; neither can be replaced by arbitrary successful MMIO responses.
* [amdgpu_discovery.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_discovery.c):
  `CHIP_RAVEN` selects Vega10 register bases, one SDMA instance, one VCN instance
  and two UMCs. Its Raven2 branch selects different IP versions, including GC
  9.2.2 and NBIO 7.0.1 versus GC 9.1.0 and NBIO 7.0.0. These are driver selections,
  not proof of guest-visible reset values or a fully specified device.
* [soc15.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/soc15.c):
  early initialization reads the hardware revision through
  `amdgpu_device_get_rev_id`; Raven-family handling uses Raven2/Picasso flags and
  revision-dependent power/clock capabilities. PCI ID alone is insufficient.

Downloaded source SHA-256 values, for reproducibility:

| File | SHA-256 |
| --- | --- |
| amdgpu_drv.c | `eeb250baf97e4603198934dbb86a9211a28f9e97fbaa1ea2edf668bffbc7d548` |
| amdgpu_device.c | `f1996ad88db6d118903f1bbe6d895cd513ab4def312e0165345a66d9f254da85` |
| amdgpu_discovery.c | `27fe4e70270f43320ada4812e87c122e29d896628fe04b2c2cba8c36e61611ef` |
| soc15.c | `916202ef77999a547e4a45ff1b8708ecdd48f7bc297f57566248da6a8b6f3eb8` |

## Acceptance gates

The user-selected alternative is now VirtIO GPU on the original Eve image,
whose ROOT-A contains the original driver. See the
[VirtIO transport evidence](virtio-pci-discovery.md) and
[Eve startup/TPM investigation](eve-tpm-polling.md). This is an independent
virtual-device route; it does not resolve the physical Gumboz hardware profile.
The [opt-in VirtIO 2D diagnostic](virtio-control-integration.md) now completes
GET_DISPLAY_INFO, services original-driver interrupts and creates card0 and
renderD128. Original modetest also performs a 1024x768 modeset and resource
lifecycle. Visible Windows presentation and graphical login remain unproven.
The separate stop-only probe is retained as a control.

1. Resolve and record the coherent hardware profile. Trace the original probe's
   register, ROM, memory, firmware and interrupt dependencies for that profile.
2. Implement PCI/BAR and documented device behavior with explicit unsupported
   accesses. Capture original-driver initialization logs; require successful DRM
   registration and appropriate device nodes. This alone is not desktop success.
3. Implement the required GPU memory translations, command execution, completion
   and interrupt semantics. Verify original userspace buffer allocation and
   rendering with observable output, rather than fabricated completion fences.
4. Implement connectors, modesetting, scanout and Windows presentation. Verify
   that displayed pixels come from guest-rendered buffers and that updates work.
5. Boot with original init and dm-verity, reach Google's original login UI, and
   verify sustained rendering and input. Preserve logs, boot arguments, device
   configuration and image hashes. Report remaining services separately.

Every device-model change must run the full `scripts/test-windows.ps1` suite, retaining
the firmware, installed-root, TPM and persistence tests. Extend regression
coverage as each guest-visible graphics behavior is verified. A login screenshot
does not establish authentication, networking, updates, hardware-backed security,
or complete Chromebook equivalence.

## Timing dependency still open

The original ATOM clock and pixel-clock command graphs are now inspectable, and
INDEX/DATA transport plus an explicit-backend clock mailbox have component tests.
Neither provides a working pixel-clock consumer. The source-backed
[DCN1 timing contract](dcn1-timing-contract.json) records the exact register
layout and frequency-query units while leaving reset, control-status lifecycle
and phase-update behavior unresolved. The next timing milestone requires an
observable consumer driven by the actual applied reference clock and original
guest programming; stored clock rates or successful mailbox tests alone do not
meet it. The original probe still cannot pass the unknown revision strap.

## Independent synchronization progress

The [SDMA comparison-wait implementation](graphics-independent-progress.md)
adds documented ordered and not-equal predicates, including tests that observe
CPU changes through GART-mapped system RAM and release a real VRAM fence.
This is component evidence only. The pinned driver already used supported
equality waits; these additions do not move the original probe past STRAP0 or
establish DRM registration, display output or graphical login.

## Subsequent console input evidence

Original Eve init now has an instrumented integration test for udev keyboard
classification, Ctrl+Alt+F2 switching and visible original-frecon key echo through
VirtIO 2D. See [console input evidence](eve-console-input.md). This establishes
console interaction only; ChromeOS graphical login remains unachieved.
