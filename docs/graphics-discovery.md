# Original ChromeOS graphics failure and available drivers

## Native GPU capability matrix

This table is the current source-of-truth for graphics paths exposed by the
native Windows backend. “Component” means host-side behavior has focused tests;
it does not mean the unchanged ChromeOS guest has initialized the device.

| Profile | Guest driver evidence | Implemented host capability | Guest result | Boundary |
| --- | --- | --- | --- | --- |
| Eve / VirtIO 2D | `CONFIG_DRM_VIRTIO_GPU=m`; module is in ROOT-A, not recovery initramfs | VirtIO 1.0 PCI transport, 2D resources, backing, transfer, scanout, flush, cursor, EDID and config-change interrupts | Original `virtio_gpu` loads late; frecon has already selected headless mode. Chrome exits because the unchanged ROOT-A lacks `virtio_gpu_dri.so` and `kms_swrast_dri.so` | No VirGL/3D or injected guest libraries |
| Eve / Kaby Lake i915 | `CONFIG_DRM_I915=y`; packaged Iris renderer | PCI identity, BAR/GGTT, forcewake, GT reset/interrupt state, vblank timing and owner-driven active-plane pixel fetch | Older Eve image reaches the preserved reset boundary. Newer 16883.10.0 image reaches a 32-bit read at `BAR0+0xA188` and stops explicitly before DRM registration | `FORCEWAKE_MT` read semantics and Eve topology remain explicit; see [newer image audit](eve-16883-graphics-audit.md) |
| CML / i915 | i915 source/profile only; no successful Eve guest integration | Documented PCI/BAR/GGTT/GMADR component profile and explicit inferred opt-in | Guest probe stops at unresolved CML topology/DFSM behavior | No fabricated DFSM, display timing, or reset completion |
| Gumboz / AMDGPU | AMDGPU built in; original Radeon userspace is present | SDMA polling/fence, TRAP→IH ring publication, synthetic interrupt routing, and explicit MMIO/aperture boundaries | No guest AMDGPU initialization; primary DRM device is absent | NBIO STRAP0, VRAM mode and ASF01 remain evidence-blocked |
| UDL / EVDI | UDL built in; EVDI module packaged | UDL protocol encoders and owner-supplied bounded USB bulk transport | Not attached to guest; no USB host controller | USB host-controller topology, DisplayLink firmware and guest DRM attachment remain unsupported |

The matrix deliberately separates a supported device contract from the later
guest milestones: original-driver initialization, `/dev/dri` creation, and
graphical login. A passing component test must not promote any of those claims.

## Primary-track acceptance gates

Current evidence boundary after the resumed ROM investigation: conditional RV2
ROM pairing, complete decoding of the discovered ASIC-init command graph, and
scratch-allocation ownership do not establish the raw Gumboz NBIO strap. This
same integration barrier persisted through the pairing, ASIC-init, decoder,
scratch-ownership and register-interface investigations. No source-backed
executable board profile was established; `strap_known` remains false.

The next identified transport gap is VRAM-mode MM_INDEX/MM_DATA/MM_INDEX_HI.
The pinned `amdgpu_device_mm_access` writes INDEX with bit 31 set, writes HI
from `pos >> 31`, then transfers a dword through DATA. This establishes a
driver-used address encoding, not the complete hardware contract. The current
model intentionally supports register-mode transport only. Initial state,
memory-access gating and access side effects need applicable evidence before
adding VRAM mode; a stored HI value alone would not implement it.

The primary graphics integration effort is blocked on that missing board
identity and hardware behavior evidence. This is not completion or proof of
impossibility. Link software-CPU research remains a separate unimplemented
OS-execution path; switching to it does not resolve the Gumboz desktop gate.

Gumboz on WHP is the primary platform; Link software CPU work is independent.
Keep the installed serial-login regressions in `scripts/test-windows.ps1` mandatory
while graphics changes are developed. `test_installed_boot.py` checks original
init, dm-verity and persistent TPM-backed state; `test_fresh_installed.py` also
checks preserved original partitions and the separate verified-GPT loader path.
Neither test establishes original firmware execution or a working desktop.

The next GPU research result must close an actual profile or behavior gap. The
current `gumboz-hardware-profile.json` still lacks the exact GPU revision, raw
NBIO strap, subsystem IDs, BAR sizes, UMA configuration, ROM pairing and panel
EDID. A generated register default or a revision borrowed from a related board
does not close those gaps. Preserve the explicit unknown-strap stop until a
coherent source-backed profile is available. The manifest is a research
inventory, not a configuration to instantiate by replacing null fields with zero.

Evidence levels remain separate: host component tests; original AMDGPU driver
integration; then functional DRM/KMS, rendering, scanout, input and original
graphical login. The existing probe stops before root mount and DRM registration;
its expected-stop tests cannot replace the working serial-login baseline.

## Published board-family identity

Follow-up inference: the pinned `soc_util.c` explicitly identifies Pollock as
RV2 silicon. Together with the published Gumboz/Pollock identity and the
`graphics.c` RV2 remapping rule for physical 1002:15d8, this supports
`gumboz-pci1002-15dd-c4.rom` as the conditional expected ROM candidate.
`gumboz-hardware-profile.json` records the premises and source hashes separately
from its unresolved executable-profile fields. This is not an observation of
the firmware's actual CPUID/HOB inputs or execution. The candidate does not
establish the raw NBIO strap, PCI revision, or ROM lookup execution; the runtime
selector continues to require those inputs rather than accepting a board name
as CPU evidence. No runtime profile value is changed.

The [Chromium device reference](https://www.chromium.org/chromium-os/developer-library/reference/development/developer-information-for-chrome-os-devices/)
identifies Gumboz as an HP Chromebook x360 14a on zork/dalboz with the **Pollock**
platform. The `soc/amd/picasso` coreboot directory name covers multiple related
SoCs and is not evidence that Gumboz is specifically Picasso B1.

HP's [June 2021 service guide, M73770-001](https://kaas.hpcloud.hp.com/pdf-public/pdf_12141339_en-US-1.pdf)
identifies the 14a-cb0xxx / 14az-cb000 family with an AMD 3015Ce and integrated
Radeon graphics using shared memory. It lists 4/8-GB memory, eMMC storage, and
HD/FHD eDP panel options. These are family-level facts, not a mapping of ChromeOS
SKU 1518796801 to an exact motherboard, panel, GPU revision or memory reservation.

The machine-readable [hardware reference](gumboz-hardware-profile.json) preserves
these source URLs and downloaded hashes, with unresolved low-level fields null.
Do not use the generic source-directory name, ROM suffix or GPU fixture values
to fill those fields. Published platform identity narrows the target but does not
authenticate CPUID, FSP silicon-ID, PCI revision, NBIO strap or panel EDID values.
The existing diagnostic VM's 512-MiB RAM and NVMe disk are compatibility choices,
not proof of a stock-equivalent Gumboz hardware configuration.

The installed Google kernel mounts its original verified root, starts `/sbin/init`,
and reaches the stock serial login. The existing `chronos` account can log in with
no password. `sudo -n` requests a password, but the UI/Chrome log files are readable
without elevation. No accounts, guest binaries, boot arguments, or root contents
were changed for this inspection.

`python tools/probe_installed_services.py` reuses the recorded installed boot
arguments and existing TPM state, adds serial input, logs in, and reads the logs.
It waits four seconds after login so Chrome has time to start. It preserves the
command in `logs/installed-service-probe-command.json` and serial output in
`logs/installed-service-probe.log`. A completed command marker is required; an
echoed command line alone does not count. The guest may restart its serial console
when the failed UI job is restarted, so collection happens before that restart.

## Observed blocking failure

The original Chrome 154.0.8037.154 log reports:

```
FATAL chrome: [ui/ozone/platform/drm/host/drm_display_host_manager.cc:246]
Failed to open primary graphics device.
```

There is no `/dev/dri` directory. Earlier, original frecon reports `No suitable drm
driver found`. The UI process subsequently exits with status 2 and restarts Chrome.
This establishes a missing primary DRM device as an immediate desktop blocker;
it does not establish that graphics is the only remaining blocker.

Other observed errors include missing CPU-frequency sysfs files in crash reporting,
unavailable pstore-pmsg support, and TPM NV authorization/locking failures during
encrypted-state initialization. The reference engine defines the observed decimal
329 as TPM_RC_NV_AUTHORIZATION and 328 as TPM_RC_NV_LOCKED. They must be diagnosed
as real security-state issues, not changed to success responses. Reaching `TPM ready`
does not establish successful key finalization or all ChromeOS security services.
The later [TPM OS handoff change](tpm-os-handoff.md) fixes this particular NV
authorization mismatch and demonstrates key reuse; the graphics failure remains.

## Exact image inventory

### Cross-image early-display inventory

The same hash-pinned ROOT-A inventory was run against the other locally preserved
original recovery images. This is a packaging comparison only; it does not imply
that any image boots on a different board profile.

| Image | Kernel graphics evidence | Early fallback evidence | Userspace renderer evidence | Assessment |
| --- | --- | --- | --- | --- |
| Eve `15886.44.0` | `CONFIG_DRM_VIRTIO_GPU=m`; `virtio-gpu.ko` and dependencies in ROOT-A; i915 built in | No simpledrm/simplefb/EFI/VESA fallback; VirtIO module absent from recovery initramfs | `iris_dri.so`, no VirtIO/swrast DRI library | Best VirtIO host target, but still blocked before `frecon` by guest packaging and renderer mismatch |
| Hatch `16836.33.0` | `CONFIG_DRM_I915=y`; no VirtIO GPU or simpledrm; EVDI is modular | No enabled fbdev/EFI/VESA fallback in recorded config | `libgallium_dri.so` with Iris support; no VirtIO GPU path | Intel/i915 candidate only; requires matching Intel topology and firmware contract |
| Link `10895.78.0` | `CONFIG_DRM_I915=y`; no VirtIO GPU or simpledrm; EVDI is modular | No enabled EFI/VESA fallback in recorded config | `i965_dri.so` | Older Intel/i915 candidate; CPU and firmware compatibility remain separate blockers |
| Gumboz/Zork `16805.36.0` | No VirtIO GPU or simpledrm; UDL built in and EVDI modular | No enabled fbdev/EFI/VESA fallback in recorded config | `radeonsi_dri.so` | AMD-only profile; NBIO/VRAM/firmware evidence stops remain intact |

The image hashes, kernel releases, module-index hashes, and config hashes are
captured by `tools/inspect_virtio_image.py`; userspace pathname and library hashes
are captured by `tools/audit_renderer_tree.py`. Neither tool modifies or executes
guest contents. No image is promoted to a new board profile from this inventory.

Run `.venv-tools/Scripts/python.exe tools/inspect_graphics.py`. It hashes the
entire recovery image against the preserved expected SHA-256, opens ROOT-A read-only,
and writes `logs/stock-graphics-inventory.json` with kernel-module inventories,
directory listings, and graphics-library hashes.

The original kernel has AMDGPU and its helper modules built in. It also has the
USB `udl` display driver, while `evdi.ko.gz` appears in the loadable module inventory.
The hash-pinned Eve ROOT-A inventory records `virtio-gpu.ko`, `virtio_dma_buf.ko`,
and `ttm.ko`, but `CONFIG_DRM_VIRTIO_GPU=m`; those files are not in the recovery
initramfs. The same config has `CONFIG_DRM_I915=y` and `CONFIG_DRM_UDL=y`, but
`CONFIG_DRM_FBDEV_EMULATION`, `CONFIG_FB_EFI`, and `CONFIG_FB_VESA` are disabled,
and no `simpledrm`, `simplefb`, `efifb`, or `vesafb` entry appears in the packaged
module indexes. Thus there is no evidence-backed early simple-framebuffer fallback
for `frecon` in this image. The `/usr/lib64/dri` directory contains only
`radeonsi_dri.so`.
The original Radeon Vulkan library and minigbm are also present.

The [release-R154 minigbm helper source](https://chromium.googlesource.com/chromiumos/platform/minigbm/+/34003c9c8b50661346e49b06389a028ce970f539/minigbm_helpers.c)
marks `udl` and `evdi` as display/USB/**blocked**, and excludes blocked devices in
primary-device selection. This is pinned release-branch source, not a demonstrated
source-to-binary match for the installed minigbm library. Together with the image
inventory, it gives no established stock primary-rendering fallback through these
USB drivers. Their presence alone is not proof of a usable desktop GPU path.

## Original AMD option ROMs

Scratch ownership follow-up: ATOM `FB` operands in the pinned Linux interpreter
access `atom_context.scratch`, indexed using `fb_base` and the operand index.
They do not directly access a GPU BAR. `atom_op_setfbbase` changes interpreter
state. Workspace indexes 40h/41h are the interpreter's quotient/remainder
slots, rather than ordinary GPU registers.

In both original ROMs, `vram_usagebyfirmware` is revision 2.1, 12 bytes, and its
start-address, firmware-size and driver-size fields are all zero. The pinned
`amdgpu_atomfirmware_allocate_fb_v2_1` therefore requests zero driver scratch
bytes; `amdgpu_atomfirmware_allocate_fb_scratch` substitutes 20 KiB and allocates
it with `kzalloc`. This establishes the software allocation path if executed,
not a GPU memory reservation or proof that driver initialization reached it.
Leave these operations to the original guest interpreter rather than creating
a virtual GPU framebuffer window for the static decoder's FB operands.

Sources are the pinned `downloads/zork-kernel-atom.c` (ATOM_ARG_FB read/write,
SET_FB_BASE), `zork-kernel-atom.h` (workspace definitions), and
`zork-kernel-amdgpu_atomfirmware.c` (v2.1 scratch allocation). The values were
read from both hash-pinned ROMs using their parsed table offsets. This narrows
the hardware work to actual register and device interactions; it provides no
NBIO identity, AUX completion, I2C response or successful clock programming.

The subsequent decoder update resolves the SET_FB_BASE analysis limit described
below. `python tools/inspect_atom_control_flow.py --command asic_init` now
decodes all 16 statically discovered command tables in each ROM with no missing
table or unsupported opcode: 1022 instruction locations for 15d8/c1 and 1024
for 15dd/c4. These counts are static coverage, not execution progress.

SET_FB_BASE consumes an attribute and standard source operand, matching
`atom_op_setfbbase` in the pinned kernel interpreter. In both original AUX
tables, offsets 88h and 19Ah select workspace sources 41h and 40h; I2C offset
189h selects workspace 41h. The decoder records these unresolved operands and
does not invent their runtime values or framebuffer accesses.

The ten control-flow tests pass, including operand widths/alignment encodings,
truncated input, the original AUX/I2C operations, and existing clock graphs.
The two new tests failed on unsupported opcode 3Bh before the decoder change.
Output is `logs/stock-atom-asic-init-control-flow.json`. No device model changed;
the full Windows suite was not rerun for this host inspection-tool update.

ASIC-init follow-up (2026-11-20): a read-only traversal using the existing
`parse_atom` and `decode` helpers found 16 potential command tables from
`asic_init` in each hash-pinned original ROM. The root table contains 21 decoded
instruction locations and calls power gating plus internal commands 21, 22,
24, 25, 26 and 61. Recursive dependencies include AUX and I2C transactions.
Both traversals stop decoding those two tables at opcode 3Bh, at offsets 88h
and 189h respectively. The pinned kernel interpreter identifies this as
SET_FB_BASE; the current static decoder does not implement it.

`logs/stock-atom-asic-init-research.json` preserves the partial graphs and each
unsupported decode explicitly. This is not a complete dependency inventory,
executed initialization or proof that no strap-related code exists elsewhere.
The master data table's `asic_profiling_info` entry is absent in both ROMs.
The available GFX-info v2.2 layout describes IP versions, topology maxima and
register addresses, not a raw NBIO strap field. These inspected tables cannot
justify choosing the unknown STRAP0 value. No runtime model was changed.

`python tools/extract_gpu_roms.py` verifies the preserved Gumboz AP SHA-256,
finds the original uncompressed CBFS option-ROM entries, and validates their PCI
headers, lengths, identities, and byte checksums. Three copies of each ROM in the
AP image agree byte-for-byte. Existing differing output files are never overwritten.

| Original CBFS entry | Bytes | SHA-256 |
| --- | ---: | --- |
| `pci1002,15d8,c1.rom` | 54272 | `7e163ca6016b404b4064d271df1a77960d19aa542d0aaed3beb7fb50595b77de` |
| `pci1002,15dd,c4.rom` | 54272 | `57e34ca58781d979ccff256240502c35ac319defb5aa6f949f516396ce74606b` |

Outputs are `images/gumboz-pci1002-15d8-c1.rom` and
`images/gumboz-pci1002-15dd-c4.rom`; CBFS/payload offsets are recorded in
`logs/gpu-roms.json`. Extraction and byte-checksum validation are not firmware
execution or cryptographic signature verification.

Both ROM variants are bundled in the same AP image. That does not identify which
GPU/revision is physically fitted to this Gumboz SKU. The compatibility manifest
therefore leaves `selected_board_gpu` unset. Before exposing an AMD PCI identity,
confirm its pairing with the chosen CPU/SoC profile, original ROM, and board
configuration. The pinned Dalboz device tree places the integrated GPU behind
the internal PCI 8.1 bridge, with display audio and other SoC functions alongside it.

### ROM lookup identity is not physical PCI identity

The pinned coreboot [graphics.c](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/picasso/graphics.c)
remaps physical `1002:15d8` to lookup identity `1002:15dd,c4` when
`soc_is_raven2()` is true; otherwise it uses `1002:15d8,c1`.
The ROM's PCIR device ID and CBFS revision suffix must therefore not be copied
into a virtual PCI configuration as evidence of the fitted GPU.

The corresponding [soc_util.c](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/picasso/soc_util.c)
detects Raven2 from Family 17h Model 20h CPUID or bit 30 of the FSP silicon-ID
field. Some Raven2 silicon can report a Family 17h Model 1xh CPUID. A CPUID alone
does not always settle the selection. These rules explain ROM lookup; they do
not establish the hardware revision, fitted display, or exact Gumboz SKU hardware.

`python tools/resolve_gpu_rom.py --pci-id 0x100215d8 --cpuid 0x00820f01`
evaluates that **candidate input**, verifies the selected original ROM SHA-256,
and prints JSON without changing VM configuration or guest artifacts. Apparent
Picasso/Raven1 requires explicit `--hob-silicon-id` evidence. Unknown silicon is
rejected rather than reproducing firmware's fallback. A caller-supplied zero is
an assertion of a known field value, not permission to infer zero from absence.
The result keeps `selected_board_gpu` unset and does not authenticate its inputs.

Source SHA-256: graphics.c
`904e9d677fa85b9e8e3ccc1df5e758be52e442bb61be19cd7765c1a3ad70590f`;
soc_util.c `d446ba9fcdf781442931def946341c0690fbb796d297517049e2027173716468`;
include/soc/cpu.h `d1de71c8c7641c00d0818794933d3ec12f1c6abbed62980bc4bbc8fedcd1e5ee`.

Separately, the matching kernel's
[nbio_v7_0.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/nbio_v7_0.c)
reads its internal revision from `RCC_DEV0_EPF0_STRAP0`'s
`STRAP_ATI_REV_ID_DEV0_F0` field. That register field is distinct from both the
PCI configuration revision and the CBFS lookup suffix. Its modeled value still
requires profile evidence.

The matching NBIO 7.0 generated headers locate that field at bits 27:24
(`0x0f000000`, shift 24), register offset `0x000f` with base index 2. The offset
is a SOC15 register index, not a BAR-relative byte address by itself. The header
default `0x300015dd` is not evidence of the strapped value on Gumboz Raven2 and
must not be used to manufacture a board revision. Sources:
[offsets](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/nbio/nbio_7_0_offset.h),
[masks](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/nbio/nbio_7_0_sh_mask.h),
[defaults](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/nbio/nbio_7_0_default.h).

### Register access component

`src/amd_gpu_regs.c` implements the documented 32-bit access mechanism with
a single callback backend for direct and indirect registers. The opt-in WHP probe
below now attaches it through the NBIO backend; the normal boot has no GPU attached.

The source address chain is:

* [vega10_reg_init.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/vega10_reg_init.c)
  assigns NBIO bases from
  [vega10_ip_offset.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/vega10_ip_offset.h):
  instance 0 segment 0 is zero; segment 2 is `0xd20` dwords.
* INDEX2/DATA2 are indices `0xe`/`0xf`, base index 0, producing BAR-relative byte
  offsets `0x38`/`0x3c`. The revision strap is `(0xd20 + 0xf) * 4 = 0x34bc`.
* `amdgpu_device_rreg` accesses `reg * 4` directly when inside the BAR aperture,
  otherwise calls the indirect reader with that byte address. The indirect reader
  writes INDEX2, reads it back, and reads DATA2. The indirect writer uses the same
  target-address convention. The model therefore passes byte addresses to the
  backend without another multiplication by four.

The aperture size is an explicit initialization parameter, not a claimed Gumboz
BAR size. Reset invalidates the modeled index until an explicit write; its hardware
reset readback is not asserted. Only aligned dword operations are supported.
Unknown targets, unaligned targets, and indirect self-access to the index/data
registers reject explicitly. Callback failures preserve caller read output;
callbacks must themselves preserve device state on failure. Backend lifecycle and
register semantics belong to the eventual device model.

The native test covers coherent direct/indirect writes, a target outside the direct
aperture, index readback, rejection of unsupported targets and widths, atomic
invalid initialization, and index invalidation. Its sample revision value is a
synthetic fixture, not evidence of the fitted silicon. This component does not
establish successful original-driver probing, DRM registration or graphics output.

### NBIO memory backend

`src/amd_gpu_nbio.c` supplies three registers to that access component:

| BAR-relative byte offset | Register | Implemented behavior |
| --- | --- | --- |
| `0x34bc` | RCC_DEV0_EPF0_STRAP0 | Reads explicit caller-supplied raw strap; writes unsupported |
| `0x378c` | RCC_CONFIG_MEMSIZE | Reads actual supplied backing size in MiB; writes unsupported |
| `0x387c` | BIF_FB_EN | Bits 0/1 control framebuffer reads/writes independently |

Offsets use NBIO instance 0 segment 2 (`0xd20` dwords) plus register offsets
`0xf`, `0xc3`, `0xff`. The matching
[gmc_v9_0.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/gmc_v9_0.c)
multiplies the NBIO memory-size result by 1024 * 1024 for its non-APP-APU branch.
`nbio_v7_0_mc_access_enable` sets or clears the documented FB_READ_EN and
FB_WRITE_EN bits. The modeled framebuffer access functions enforce those gates
on real bytes; they do not simply retain the control value and ignore it.

The caller owns the backing allocation and supplies an explicit initial FB_EN
and raw strap. Initialization neither invents these values nor clears the memory.
Memory size must be a nonzero integral number of MiB representable by the register.
Disabling access preserves memory; re-enabling exposes the same bytes. Range
checks reject overflow, out-of-bounds and empty accesses without partial writes.
Unsupported FB_EN bits reject atomically. No write semantics are asserted for the
strap or size registers; those writes fail rather than pretending to be accepted.

The native test connects this backend to the direct/indirect access component,
checks each gate and the end of a 2-MiB fixture, and verifies rejected operations
preserve modeled state. The fixture is not a Gumboz memory or silicon profile.
No GPU virtual-address translation, caching, firmware engine, graphics execution,
display scanout, hardware reset lifecycle or WHP PCI integration is implemented
by this backend. It does not yet make the original kernel discover a DRM device.

### PCI memory BAR component

`src/pci_memory_bar.c` supplies reusable 32-bit and 64-bit memory BAR behavior
for eventual GPU PCI integration. Size, initial base, width and prefetchability
are explicit inputs; the component selects no GPU identity or board-specific BAR
layout. It does not implement a complete PCI configuration header.

The matching kernel's
[drivers/pci/probe.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/pci/probe.c)
`__pci_read_base` saves the BAR, disables decoding where appropriate, writes all
ones, reads the mask, and restores the BAR. A 64-bit BAR uses two configuration
dwords. Attribute bit definitions come from
[pci_regs.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/include/uapi/linux/pci_regs.h).

The model keeps type/prefetch attributes immutable and masks address writes to
the configured power-of-two size. Low and high halves update independently;
there is no special probe flag retaining an old address behind all-ones readback.
Byte/word/dword configuration accesses are supported when naturally aligned.
Translation receives the owning PCI function's memory-enable state and rejects
disabled decoding, empty transfers, and transfers crossing the aperture. Bounds
use subtraction to avoid address-plus-length overflow. Device-level address
conflicts and PCI command state remain the owning function's responsibility.
The 32-bit form rejects sizes of 4 GiB or greater: at exactly 4 GiB its sizing
address mask would be zero and the stock probe treats it as absent. The test
retains 2-GiB acceptance and covers this rejection without state changes.

The native test exercises 32/64-bit mask readback, restoring/relocating bases,
addresses above 4 GiB, partial writes, immutable attributes and boundary checks.
Test aperture sizes and addresses are synthetic. Connecting this component to
WHP and to the NBIO/framebuffer backend remains required before a stock-driver
probe; passing these host-side tests does not demonstrate that probe.

A [published owner log for a Lenovo Vilboz360](https://www.mail-archive.com/misc@openbsd.org/msg197823.html)
reports an AMD 3015Ce, family/model/stepping 17-20-01, and a GPU described by
OpenBSD as ATI Picasso with PCI revision `0xea`, behind PCI 8.1. It uses
MrChromebox-2603.1 firmware and OpenBSD, not the stock Gumboz firmware/OS. This is
related-board evidence only: it neither fills Gumboz's unresolved revision fields
nor supplies the raw NBIO strap. In particular, the reported PCI revision is not
the `c4` ROM lookup suffix. Local snapshot:
`downloads/vilboz360-published-openbsd-log.html`.

The next PCI function must account for BAR2 as well as BAR0 and BAR5. The pinned
[amdgpu_doorbell_mgr.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_doorbell_mgr.c)
`amdgpu_doorbell_init` rejects BAR2 marked IORESOURCE_UNSET and a zero calculated
doorbell count. It obtains the doorbell base/size from BAR2 and reserves additional
doorbells for Vega-class hardware. An empty BAR2 is therefore not an established
fallback for this GPU. Providing its aperture also requires eventual functional
doorbell handling; silently accepting writes would not implement command submission.

### Combined aperture handler

`amd_gpu_apertures` now connects the three BAR descriptors to the existing NBIO
and register-access models. A decoded BAR0 transaction accesses actual backing
memory through FB_EN gates; BAR5 transactions reach the direct/indirect register
backend. BAR2 transactions explicitly fail because no engine implements doorbells.
The handler receives memory-decode enable from its caller and rejects access when
disabled. It checks complete transfer ranges and rejects overlapping apertures,
including overlap introduced by later BAR relocation. This is a conservative
unsupported-configuration response, not a claim about physical bus contention.

Initialization validates descriptor shapes and backing capacity atomically. It
does not authenticate profile evidence or choose identity/revision values.
The object owns an internal pointer from register access to NBIO state and must
remain at a stable address; callers must not copy it after initialization. Backing
memory remains caller-owned. Relocation changes address decode while preserving
the NBIO and framebuffer contents. The experimental probe below supplies partial
PCI header/command handling and WHP attachment with a reserved address window.

The native integration test checks transactions through physical BAR addresses,
register-controlled memory gates, relocation, unchanged read output on failure,
and explicit rejection of doorbell access. The stock-driver probe below now runs
through this handler; graphical boot remains unimplemented.

Next device-model work must implement the selected AMDGPU driver's actual PCI/BAR,
ROM, MMIO, interrupt, memory-management, command-submission, and display contracts.
The recovered ROMs are inputs to that work, not substitutes for a functioning GPU.
A partial diagnostic GPU device is now exposed only by the opt-in probe below;
it does not implement a graphical desktop.

## Experimental WHP stock-driver probe (2026-11-18)

Reproduce with:

```powershell
python tools/boot_installed_tpm.py --verified-gpt --gpu-probe --seconds 20 --log-prefix logs/gpu-probe-installed
```

Exit code **1 is expected** for the currently unsupported register access. A
deadline exit or merely seeing a PCI ID does not satisfy the regression test.
The helper selects the original installed kernel with the existing host-side
signature gate and retains normal init/dm-verity boot arguments. No guest code,
kernel parameters, module or root filesystem is changed for graphics probing.

This is explicitly an experimental device, not a selected physical Gumboz GPU:
`00:03.0`, AMD `1002:15d8`, model revision 0, no subsystem identity, IRQ pin, MSI
capability or option ROM. The ID selects the published original Raven/APU driver
path. Revision zero denotes the experimental model, not an inferred silicon
stepping. BAR0 has 16 MiB of zeroed virtual backing, BAR2 reserves 8 KiB and BAR5
512 KiB. These allocations and the flat PCI placement are diagnostic design
choices, not measurements of Pollock hardware. The probe advertises no successful
firmware execution, rendered display, completion fence or security property.

The entire `0xc0000000..0xdfffffff` window is reserved while probe mode is active,
including while GPU memory decoding is disabled. GPU BAR placements are bounded
to it; NVMe relocations into it are rejected without changing the NVMe BAR.
All-ones NVMe sizing writes retain the existing NVMe model's probe semantics.
GPU legacy VGA I/O, unknown MMIO and hardware reset stop explicitly. Doorbell
operations remain unsupported. Ordinary boots do not attach this device.

Observed original-driver output:

```text
amdgpu 0000:00:03.0: enabling device (0000 -> 0002)
[drm] initializing kernel modesetting (RAVEN 0x1002:0x15D8 0x0000:0x0000 0x00).
[drm] register mmio base: 0xD1000000
[drm] register mmio size: 524288
GPU probe unsupported MMIO read GPA=0xd10034bc size=4
MMIO emulation failed at GPA 0xd10034bc: 0x8
```

The driver lists its selected IP blocks, including soc15_common, gmc_v9_0, PSP,
display, GFX9, SDMA and VCN. Listing these blocks does not prove their hardware
initialization. The failing address is BAR5 plus the previously derived `0x34bc`
NBIO strap offset. `strap_known=false` causes rejection without changing read
output; the zero placeholder in the structure is never returned as strap data.

Artifacts: `logs/gpu-probe-installed.log`, `-command.json`, and `-selection.json`.
The permanent `test_gpu_probe_guest.py` requires actual driver initialization
messages and the exact failing MMIO address. The fault occurs before root mounting
and normal userspace startup; separate existing tests establish those without
GPU attachment. The next probe step needs an evidence-backed revision/register
profile and subsequent hardware semantics, not a guessed read value to advance.

## Revision-strap evidence follow-up (2026-11-18)

AMD's published upstream change
[`7e4545d372b560df10fa47281ef0783a479ce435`](https://lists.openwall.net/linux-kernel/2019/03/12/920)
establishes that Raven2 internal revision IDs start at `0x8`; the corresponding
external revision starts at `0x81`, using internal revision plus `0x79`.
This is a family-level mapping, not a Gumboz register dump.

The matching kernel's
[NBIO reader](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/nbio_v7_0.c)
extracts internal revision using mask `0x0f000000`, shifted by 24. Its
[SOC15 initialization](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/soc15.c)
sets the Raven2 flag for internal revisions at least eight and applies that
external-revision mapping. Other branches use Picasso revision plus `0x41`,
Raven revision one plus `0x20`, or revision plus one. These values must not be
confused with the PCI configuration-space revision byte or a coreboot ROM suffix.

The matching generated
[NBIO field definitions](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/nbio/nbio_7_0_sh_mask.h)
describe the complete register:

| Bits | STRAP0 field |
| --- | --- |
| 15:0 | Device ID |
| 19:16 | Major revision |
| 23:20 | Minor revision |
| 27:24 | Internal ATI revision |
| 28 | Function enable |
| 29 | Legacy device type enable |
| 30 | D1 support |
| 31 | D2 support |

The generated
[default header](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/nbio/nbio_7_0_default.h)
contains `0x300015dd`. It does not establish the strapped/fused value on Gumboz,
and its device-ID field differs from the experimental PCI device's `0x15d8`.
Neither that constant nor a composite made from an assumed Raven2 revision is
accepted as board evidence. The related Vilboz360 PCI revision previously recorded
also does not supply this register's internal revision or remaining fields.

Result: the published evidence explains the reader and revision mapping but does
not resolve a coherent Gumboz STRAP0 value. `strap_known` remains false. No device
behavior, guest binary, boot argument, ROM selection, or success condition changed
as a result of this research.

## GFX9 depth-zero GART translation component

`src/amd_gpu_gart.c` implements the flat-table address translation used by
the non-XGMI path in the matching kernel's
[gmc_v9_0_gart_init](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/gmc_v9_0.c).
That path selects depth zero, block size zero and eight bytes per GPU page.
The table producer
[amdgpu_gmc_set_pte_pde](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_gmc.c)
writes a little-endian entry containing the address masked by
`0x0000fffffffff000`, combined with flags defined in
[amdgpu_vm.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_vm.h).

Downloaded source SHA-256 values:

| File | SHA-256 |
| --- | --- |
| amdgpu_vm.h | `fbcc825ed0d3357605b9162083a99a44abf414859e95fab807d077211fccd012` |
| amdgpu_gmc.c | `dd1830b366251c5f62a9857400992473fbdbcbacc33be6400368f927e804404b` |
| gmc_v9_0.c | `d5f59b20bc8e79cdf3b26f8bb4e2fadbd60f56605b23cbc8d7e532035c3f6751` |

The caller supplies the aperture and physical table base; the component reads
the actual eight entry bytes through a callback and translates within one 4 KiB
page. It enforces valid/read/write/execute permissions and returns system/local,
snoop and GFX9 memory-type attributes to the eventual memory executor. A failed
translation preserves the caller's output. Unaligned configuration, address
overflow, cross-page requests and unreadable entries reject explicitly.
Encryption, fragments, PRT, translate-further and other unimplemented entry bits
also reject; diagnostics are host statuses, not fabricated GPU fault registers.

This component is not yet connected to guest MMIO or a command engine. It does
not implement memory transfers, cache coherence, a TLB/invalidation protocol,
multi-level GPUVM, interrupts or completion fences. It rereads table memory for
each request. Returning cache attributes does not establish their execution
semantics. The runtime strap boundary remains unchanged. These limitations must
be resolved at integration rather than bypassed by treating translation success
as successful GPU execution.

`test_amd_gpu_gart.c`, included in the native Windows suite, uses literal
little-endian entries in a real byte buffer. It checks remapping after table
mutation, distinct system/local mappings, upper physical-address bits, all three
permissions, end-of-page access, unchanged output on rejection, and invalid
configuration without table reads.

## SDMA memory-packet execution component

`src/amd_sdma.c` executes a deliberately limited synchronous packet stream,
using the original matching driver's
[sdma_v4_0.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/sdma_v4_0.c)
emitters and AMD's
[vega10_sdma_pkt_open.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/vega10_sdma_pkt_open.h).

| Operation | Supported packet contract |
| --- | --- |
| COPY_LINEAR, opcode 1 | Seven dwords; byte count minus one, up to 4 MiB; zero endian-swap/options; 64-bit source and destination |
| WRITE_LINEAR, opcode 2 | Four header dwords, then count-plus-one data dwords; aligned destination; zero options |
| FENCE, opcode 5 | Four dwords; aligned destination and an actual little-endian 32-bit memory write |
| NOP, opcode 0 | Header count bits 29:16 encode extra padding dwords; reserved/header option bits reject |
| INDIRECT, opcode 4 | Six dwords; VMID 0, nonzero 20-bit dword count, 32-byte-aligned base, zero context-save address; no nesting |
| PTEPDE_GEN, opcode 12 | Ten dwords; aligned destination, 64-bit mask/value/increment, 19-bit count minus one; writes actual 64-bit entries |

These layouts are evidenced by `sdma_v4_0_emit_copy_buffer`,
`sdma_v4_0_ring_test_ring`, and `sdma_v4_0_ring_emit_fence`. The original driver
emits a separate TRAP packet after fences. TRAP requires an explicit event
backend and remains unsupported without one; the [IH transport](ih-transport.md)
tests real DMA publication and WHP delivery in a synthetic fixture. It does not
attach an interrupt controller to the original GPU probe. Encrypted, swapped, broadcast and other
packet forms also stop explicitly. Virtual-address overlap in copies rejects;
physical aliases and MMIO destinations are outside the backend contract.

Packets execute in order through synchronous GPU-address-space read/write
callbacks. Transfers split at 4 KiB boundaries so the backend can enforce page
translation and permissions. Copies snapshot their source before writing the
destination. A memory failure retains writes already performed, reports only
fully executed packets as consumed, and latches a host stop. Later calls cannot
execute a subsequent fence after that failure. No fabricated completion value
is returned in place of a write. This functional ordering does not specify the
hardware's bus transaction granularity or exact partial-fault side effects.

This is not yet attached to the WHP GPU. Ring fetching, pointers, doorbells,
VMID selection, microcode, GPU fault registers, interrupts and cache/coherence
semantics remain unimplemented. The stop latch is a host diagnostic, not a
claim about hardware fault recovery or reset. The caller must supply immutable
packet bytes separate from DMA memory and enforce the memory backend contract.

`test_amd_sdma.c` runs packets through the existing GART translator and real
byte-buffer page tables/data. It covers cross-page copies and writes, little-endian
fence data, permission faults before and during a copy, preserved prior writes,
blocked later fences, truncated input, invalid options, overlapping copies and
address overflow. It is part of `scripts/build-windows.ps1` and the full Windows suite.
The test backend only accepts local, unsnooped memory type zero and does not
claim to execute cache attributes or model a physical board's memory topology.

Source SHA-256:

| File | SHA-256 |
| --- | --- |
| sdma_v4_0.c | `26fabc51a9925945dfa2332888b81dd59046b144b4433cabb9c2319c6dd5d7a9` |
| vega10_sdma_pkt_open.h | `67b76881b8dac15c02e073f6a9a7d8970ce9a5a03c52949d46198dbb06a24168` |

## SDMA ring consumption component

`src/amd_sdma_ring.c` connects memory-backed ring storage to the packet
executor. The matching driver's `sdma_v4_0_ring_get_rptr` and
`sdma_v4_0_ring_set_wptr` establish byte-valued hardware pointers (driver dword
counters shift by two). `sdma_v4_0_gfx_resume` programs the ring base in 256-byte
units, a read-pointer writeback address with four-byte alignment, and writeback
enable. `sdma_v4_0_ring_insert_nop` emits counted NOP padding; the published
packet header describes its 14-bit count field.

The original
[amdgpu_ring_write](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_ring.h)
masks the pointer for storage indexing while retaining the logical counter.
[amdgpu_ring.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_ring.c)
sets the buffer mask from its power-of-two capacity and selects full-width
counters for engines with 64-bit pointer support, including this SDMA driver.
The consumer keeps byte counters separate from circular buffer offsets, including
unsigned counter rollover. Configuration rejects misalignment, invalid capacity,
overflowing address ranges, overrun and writeback overlapping the ring.

The host supplies decoded configuration; guest register programming is not yet
connected. The consumer snapshots the submitted range through the memory backend,
splitting reads at ring and page boundaries, then runs the existing executor.
It advances `rptr` only by complete packets and writes that value to the configured
memory address when enabled. A command failure preserves the completed prefix;
a writeback failure preserves executed commands and latches a host stop. Empty
submissions do no work. Counted NOP payload is consumed as padding, not interpreted
as more commands. Command writes overlapping ring or writeback addresses reject.

This is a synchronous functional component, not evidence that the original
driver has initialized a hardware queue. Snapshotting, partial-fault effects and
writeback transaction granularity are implementation limits, not asserted physical
timing or atomicity. Concurrent producers, self-modifying rings and physical
aliases remain unsupported. The memory backend still must resolve GPU address
domains and enforce translation/cache/permission semantics; the test's RAM backend
is a fixture, not the selected Gumboz memory map. Doorbells, MMIO controls,
microcode execution, VMID selection and interrupts remain separate missing work.

`test_amd_sdma_ring.c` covers a wrapped write packet, cross-page fetch, counted
NOPs, logical counter rollover, progress after a failed command, fetch/writeback
failure, protected storage, malformed configuration and disabled writeback. It
runs with the packet executor in the required native Windows suite.

Additional source SHA-256:

| File | SHA-256 |
| --- | --- |
| amdgpu_ring.h | `9a8cc7499302a9fc7b904a7924d758d1845a435835ef927a2ec09d815eafc2e9` |
| amdgpu_ring.c | `3da24e83bb74dd3b21cb77d09e6801beaa3d17a8020660a69ad18df3eefbdf9e` |

## SDMA indirect-buffer execution

The executor now handles the VMID-0 INDIRECT form emitted by the matching
`sdma_v4_0_ring_emit_ib`. That emitter documents a 32-byte-aligned buffer base
and an INDIRECT packet ending on an eight-dword boundary, writes the buffer's
dword count (not count minus one), and emits a zero context-save address. AMD's
packet header defines the VMID bits and 20-bit size field. `amd_sdma_execute_at`
accepts the logical stream byte position so the ring consumer can enforce packet
alignment even when the snapshot starts at a nonzero read pointer.

The referenced buffer is fetched into an immutable snapshot through the existing
memory backend, split at page boundaries, and then executed in order. Only after
the complete child stream succeeds does the parent consume the 24-byte INDIRECT
packet and proceed to a later fence. Child failure preserves actual earlier writes,
does not complete the parent packet, and latches the outer executor's host stop.
Commands targeting the active IB itself reject; the ring's existing protected
storage checks continue through the child callbacks. Physical aliases remain
outside the backend contract.

Nonzero VMIDs, nested INDIRECT packets, nonzero context-save addresses and zero
lengths are explicitly unsupported. These restrictions are emulator boundaries,
not claims that the hardware lacks these features. In particular, this does not
implement process-specific GPUVM or the synchronization/context-switch behavior
needed for the desktop. Nested/self-referencing buffers stop before further
fetching, rather than recursing indefinitely. Buffer range overflow, bad base or
packet alignment, unsupported size bits and truncated descriptors also stop.

The ring tests include the eight-dword WRITE/NOP body published in
`sdma_v4_0_ring_test_ib`, followed by a real parent fence write. This is a
source-derived component fixture; it does not claim that Google's original
driver has reached or passed its running IB test. Additional tests cover child
failure after a write, untouched later fences, IB self-modification, cross-page
fetch and second-page fetch failure, descriptor rejection, and address overflow.
The WHP guest's unresolved strap stop remains unchanged.

## SDMA page-table generation

`sdma_v4_0_vm_set_pte_pde` in the pinned original kernel emits the ten-dword
PTEPDE_GEN packet: destination, flags/mask, initial value, increment and entry
count minus one. The kernel emits a 32-bit increment with zero upper word.
AMD's published gem5 implementation at
[`b271367a357cbb390084884e809235d6d62b9cf5`](https://github.com/gem5/gem5/tree/b271367a357cbb390084884e809235d6d62b9cf5/src/dev/amdgpu)
provides the additional functional evidence:
[sdma_packets.hh](https://github.com/gem5/gem5/blob/b271367a357cbb390084884e809235d6d62b9cf5/src/dev/amdgpu/sdma_packets.hh)
defines a 64-bit increment and 19-bit count;
[sdma_engine.cc](https://github.com/gem5/gem5/blob/b271367a357cbb390084884e809235d6d62b9cf5/src/dev/amdgpu/sdma_engine.cc)
generates each entry by ORing the mask into the initial value plus its indexed
increment. This is published AMD-authored model evidence, not a silicon trace
or a claim that every behavior in that model matches Gumboz.

The CrOS-Box executor implements that entry-generation operation with explicit
little-endian output, unsigned 64-bit value arithmetic and a bounded maximum of
4 MiB of generated data. It rejects an unaligned/overflowing destination and
unsupported count/header bits before writing memory. It writes through the
existing page-bounded backend; a failed write preserves previously written
entries, leaves the packet incomplete and prevents later fences. It does not
validate generated entries as mappings: their contents are data until consumed
by a memory-translation unit. Generation does not perform TLB invalidation.

The regression generates a two-entry table in GPU memory, then uses that exact
memory as the GART translator's table. It verifies physical translations and
permissions, independent application of the flag mask, upper value bits and
wraparound, truncated packets, rejected fields and a partial destination failure.
This connects command execution to actual page-table contents, but does not
establish guest GPUVM initialization or desktop rendering.

Constant-fill was initially unsupported because the original emitter and generated
field definitions alone did not resolve fill-size behavior. The later OSS4-source
investigation below adds byte/dword fills. The older gem5 source cited here skips
constant-fill without implementing it; that behavior is not reproduced.

Additional source SHA-256:

| File | SHA-256 |
| --- | --- |
| gem5 sdma_engine.cc | `9a8fa390da3d7e1cb85fa285270dda9d7450f4ceae0d76fecf1a354d41a5b762` |
| gem5 sdma_packets.hh | `85acc4c8a14c447656846c8f2a7fe9b80768f1eeddc2a212c0829da35ccd65da` |

## SDMA0 queue-register adapter

`src/amd_sdma_queue.c` connects a supported register subset to the functional
ring consumer. Addresses use the published Vega10 SDMA0 segment-0 base `0x1260`
in dwords plus the offsets from the exact headers included by the matching driver:
[sdma0_4_2_offset.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/sdma0/sdma0_4_2_offset.h)
and
[sdma0_4_2_sh_mask.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/sdma0/sdma0_4_2_sh_mask.h).
This is the driver's supported field contract, not a claim that the GPU is SDMA
revision 4.2. Nearby 4.0 definitions differ: notably, their ring-size field mask
is `0x7e`, while the matching included header uses `0x3e`. Unsupported field bits
are rejected rather than borrowing a broader definition from the other header.

| BAR5 byte address | Supported behavior |
| --- | --- |
| `0x4a28` | F32 HALT bit gates queue service |
| `0x4b80` | Ring enable, size exponent in dwords, and pointer-writeback enable |
| `0x4b84`, `0x4b88` | Ring base low/high fields, combined in 256-byte units |
| `0x4b8c`, `0x4b90` | Logical byte read pointer, updated after executed packets |
| `0x4b94`, `0x4b98` | Logical byte producer pointer |
| `0x4ba0`, `0x4ba4` | Writeback address high/low fields |
| `0x4ba8` | IB enable gates INDIRECT decoding before its buffer is fetched |

Register writes configure state; the owner explicitly schedules service after
submitting a coherent producer pointer. This avoids inventing a low/high write
latching rule or pretending to implement asynchronous hardware timing. A halted
or disabled queue performs no work. Enabled service runs the actual ring executor
and writes progress through its memory backend. Fault stops persist across
halt/enable toggles; those controls do not masquerade as a hardware reset.

Initialization creates an explicit diagnostic state (halted, disabled, zero
addresses/pointers), not asserted physical reset values. Enabled rings smaller
than 256 bytes and active address/RPTR/size/writeback-policy changes are outside
this adapter's supported scope. The 256-byte lower bound is also consistent with
the cited AMD gem5 model's ring-size assertion; it is not asserted as a universal
silicon limit. WPTR and IB-enable controls can be changed while enabled. Host
execution is serialized; concurrent producers and in-flight reconfiguration are
not modeled.

Minor-pointer update (`0x4c54`), shadow polling, complete doorbell status/routing, interrupts,
microcode and other register/field semantics remain unsupported. The adapter is
not connected to the WHP probe yet, and cannot perform the original driver's full
queue initialization sequence. It is exercised through the existing direct and
indexed register-access component in `test_amd_sdma_queue.c`, including actual
memory writes, pointer writeback, halt/disable/IB gates, fault persistence,
rejected configuration and upper address/pointer fields. No register read claims
that microcode ran or a GPU is ready.

Additional source SHA-256:

| File | SHA-256 |
| --- | --- |
| sdma0_4_2_offset.h | `c2b90b5a7aaebeccb0547daf30c66a966ea9537aa1e44e6130d1328bf1e32d12` |
| sdma0_4_2_sh_mask.h | `fcdc701d6a3edc28e27ed379a522154c79262d57f2322d61a104cc80da737c1d` |

## SDMA doorbell submission through BAR2

The queue now implements the enable field of `GFX_DOORBELL` at byte address
`0x4bc8` and the selected slot in `GFX_DOORBELL_OFFSET` at `0x4c2c`. The matching
SDMA header defines enable bit 28 and offset bits 27:2. The original driver
programs that offset using `ring->doorbell_index`, while
[amdgpu_mm_wdoorbell64](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_doorbell_mgr.c)
writes a 64-bit value at that index into a
[`uint32_t *` aperture](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_doorbell.h).
Thus the encoded offset is the BAR-relative byte slot; SDMA's 64-bit submission
uses an even dword index. The queue accepts eight-byte-aligned slots and
eight-byte little-endian writes carrying a dword-aligned logical byte pointer.

The generic aperture model has an optional BAR2 write handler. Its normal PCI
memory-enable, BAR bounds and relocation checks run before dispatch. No handler
is installed by default, including in the existing WHP probe. A handler must
validate NBIO aperture-enable and engine-range routing. The component fixture
now uses the NBIO registers described below. The queue also requires its own
doorbell enable and exact selected slot.

Accepted receipt updates WPTR only. It does not execute a command, advance RPTR,
write a fence, or unhalt an engine. The existing scheduled service call consumes
the submitted range and performs the actual memory work. A stopped executor
rejects further submissions. Invalid widths, slot/pointer alignment, routing,
enable state or BAR accesses preserve queue state.

The register also contains `CAPTURED`, whose hardware lifecycle is unresolved.
After accepting a doorbell, this adapter rejects reads of `GFX_DOORBELL` without
changing the read output. It does not fabricate a captured-bit value or clear it
on enable toggles. Writes to that status bit and doorbell-log reads remain
unsupported. This is an explicit completeness boundary, so the adapter still
cannot claim full driver queue lifecycle compatibility.

The queue regression routes BAR2 writes into the engine and verifies actual
command execution/writeback, upper pointer bits, gate rejection, unchanged state
on bad writes, halted receipt, BAR relocation and the unresolved status boundary.
Guest attachment, complete NBIO routing and interrupts remain unfinished.

Additional source SHA-256:

| File | SHA-256 |
| --- | --- |
| amdgpu_doorbell.h | `5be18a6bce42879b959a05b19ed8904190f0105eb5bb5e3637a3138ec73903ae` |
| amdgpu_doorbell_mgr.c | `82a9467f7e2ecaa84aba0c717b447480ac8483c3fb3c289bc2249e7c97de744a` |

### NBIO SDMA0 routing subset

The matching kernel's
[NBIO7 implementation](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/nbio_v7_0.c)
programs `RCC_DOORBELL_APER_EN` and `BIF_SDMA0_DOORBELL_RANGE`.
Segment2 base `0xd20` and offsets `0xc0`/`0x1d0` place them at BAR5 byte
offsets `0x3780` and `0x3bc0`. Aperture enable is bit 0. The range OFFSET
mask is `0x00000ffc` (shift 2); SIZE is `0x001f0000` (shift 16).
The matching `amdgpu_doorbell.h` explicitly defines the per-engine size in
dwords; `vega10_reg_init.c` selects four, and `soc15.c` passes that size plus
the engine doorbell index shifted left once to NBIO. Thus encoded OFFSET
directly supplies the byte base, and SIZE supplies a dword count, not bytes
or a logarithmic size. SIZE zero disables routing while preserving OFFSET.

`amd_gpu_nbio_init_doorbells` requires an explicit diagnostic initial profile.
Ordinary NBIO initialization leaves these registers unknown; reads and writes
fail until a profile is supplied. This does not assert hardware reset values
or enable the feature in the WHP probe. Supported ranges must fit wholly
within the first 4 KiB doorbell page. Crossing ranges, reserved bits, other
engines, CP fallback, and later-page behavior remain unsupported.

The routing helper accepts naturally aligned 4- or 8-byte transfers only when
the entire transfer fits an enabled SDMA0 range. The queue independently
requires an 8-byte write to its selected slot. Component tests program NBIO
through BAR5, submit through BAR2, and verify actual SDMA memory work. They
also cover direct/indexed register agreement, SIZE units, page boundaries,
disabled routing, route changes, and preserved state after rejected writes.
These are component tests, not evidence that the original guest reaches SDMA.

| Additional source | SHA-256 |
| --- | --- |
| nbio_v7_0.c | `bca4319b25e9161e4571e7121681a4b214f7871bfad1a3949dbb6458757dfee3` |
| vega10_reg_init.c | `fcf1f2c8c8425676338755cfcc6ca0aa84ddad2e3900f2fc9a10c40c03a5fa2c` |
| soc15.c | `916202ef77999a547e4a45ff1b8708ecdd48f7bc297f57566248da6a8b6f3eb8` |

## SDMA constant-fill execution

The original `sdma_v4_0_emit_fill_buffer` emits opcode 11, a 64-bit destination,
32-bit source data, and a byte count minus one. Its header has FILL_SIZE zero.
The matching generated Vega10 header locates the size field at bits 31:30,
swap at 17:16 and count at bits 21:0 of the fifth dword.

AMD's published
[OSS4 fill emitter](https://github.com/GPUOpen-Drivers/pal/blob/40af910391fb8c287cb37bf520c41310bf88d405/src/core/hw/ossip/oss4/oss4DmaCmdBuffer.cpp)
provides the missing dword-mode contract: it sets FILL_SIZE=2, supplies the
complete 32-bit pattern, programs bytes minus one, and explicitly says the low
two count bits are ignored. Its
[SDMA4 packet structure](https://github.com/GPUOpen-Drivers/pal/blob/40af910391fb8c287cb37bf520c41310bf88d405/src/core/hw/ossip/oss4/sdma40_pkt_struct.h)
agrees with the matching kernel's field positions. The matching kernel's
[older CIK definitions](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/cikd.h)
also identify size zero as byte fill and size two as dword fill. That older
generation's definitions are corroboration for the size encoding, not the source
of the SDMA4 packet layout or count bias.

The executor now performs byte fills (`COUNT+1` repetitions of the low source
byte) and dword fills (`(COUNT/4+1)*4` bytes of the little-endian source pattern).
Both are limited by the documented 22-bit count. Dword destinations must be
aligned to four bytes; unaligned dword operations remain explicitly unsupported
by this model rather than being given assumed hardware behavior. Other size
encodings, swaps, suboperations and reserved fields are rejected.

Writes pass through the existing page-bounded memory backend, preserving GART
permissions. A later-page fault retains earlier writes but stops the packet,
does not retire it, and suppresses subsequent fences. Tests verify unequal-byte
patterns, byte and dword counts, ignored low count bits, translated page edges,
truncation, unsupported options, alignment, address overflow and fault behavior.
The BAR2/NBIO/queue fixture also executes a real dword fill and pointer writeback.
This is component execution, not evidence of original guest SDMA initialization.

Do not substitute the newer
[gem5 fill implementation](https://github.com/gem5/gem5/blob/795b456636e6cc2f13a858a87e9928ae90ec27b9/src/dev/amdgpu/sdma_engine.cc)
for the SDMA4 contract. At that revision its packet struct places count after
ten unused bits, unlike the matching SDMA4 headers. Its executor scales count
by the fill width and uses `memset`, which does not repeat a general 32-bit
pattern. These discrepancies prevent using it as the oracle for this change.

| Source snapshot | SHA-256 |
| --- | --- |
| PAL oss4DmaCmdBuffer.cpp | `5c19ebaa1366c29a35ed56d946f506703f37a75e3939fd0c481c085f1e2a171c` |
| PAL sdma40_pkt_struct.h | `7185d23fc8e7f63f00869a74f7cc731e25bac0fd7ea4333e4c23644845fdf7f6` |
| Matching kernel cikd.h | `818a584aaf9edf58c0bbbd8c4c3b95af600cc5a8112464dff397964d0cefed5b` |
| Newer gem5 sdma_engine.cc | `7150ed1c7a540951f750ba677fea5e1534fce1f0b92b8d9d68f86be83a7da372` |
| Newer gem5 sdma_packets.hh | `0a0ded865e1a813b5712adaf823f039b44fae5f8a246d14dec5f85e6b2386ad4` |

## Shared NBIO/SDMA aperture binding

`amd_gpu_sdma_link` replaces the test-only doorbell-routing callback with a
reusable binding between initialized aperture and queue objects. It routes both
direct BAR5 and INDEX2/DATA2 requests to the existing disjoint NBIO and SDMA
register implementations. Unsupported requests still fail; there is no generic
register storage or successful fallback. BAR2 dispatch checks the NBIO aperture
and SDMA0 range before the queue's enable/slot/width checks. BAR0 retains its
existing NBIO framebuffer access gates.

Binding supplies no reset values, strap, PCI identity, ROM, memory mapping or
initialization completion. The caller owns stationary objects and the queue's
VMID-zero memory backend for the entire binding lifetime. An already-bound
aperture is rejected without replacing its callbacks. Hot detach, reset and
concurrent producers remain unsupported. The WHP GPU probe is not bound to an
engine yet, and its unresolved strap read remains explicit.

The owner invokes service explicitly with the current PCI bus-master permission.
When that permission is disabled, pending work remains queued and no DMA backend
access occurs. This is separate from PCI memory-space enable, which controls CPU
BAR accesses. Re-enabling bus mastering allows scheduled execution; neither gate
clears a previously stopped executor. There is no implicit execution on a
register write or doorbell receipt.

The permanent `test_amd_gpu_sdma_link.c` regression uses one backing memory for
CPU BAR0 access, GPU page tables and translated GPU work. It writes actual PTEs
and commands through BAR0, programs the engine through BAR5, submits through
BAR2 and checks the fill, fence and RPTR writeback through BAR0. Deliberately
nonidentity page mappings distinguish translation from direct array addressing.
After a PTE permission change, a cross-page fill retains its first-page write,
stops on the protected second page and suppresses the subsequent fence and
pointer retirement. Bus-master gating is checked both before first execution
and with later work pending. The existing queue regression also uses this
binding, retaining its NBIO range and BAR relocation coverage.

This verifies connected component behavior. It does not establish original
driver queue initialization, a guest-visible DRM device or rendered output.
In particular `MINOR_PTR_UPDATE`, polling, captured-doorbell status, microcode,
interrupts and the coherent physical GPU profile remain unresolved.

## MMHUB0 register-controlled flat translation

The matching `sdma_v4_0_sw_init` selects MMHUB0 for the Raven-family SDMA
instance. Its Arcturus-specific MMHUB1 branch does not apply to this target.
Consequently the SDMA connection uses MMHUB0 registers, not similarly named
GFXHUB registers. At kernel revision `f1167629f209`,
[mmhub_v1_0.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/mmhub_v1_0.c)
programs VMID-zero depth zero. Start/end are logical 4 KiB page numbers, with
the end inclusive. `amdgpu_gmc_pd_addr` supplies a PDE (address plus flags),
not a shifted page number, to the table-base register pair.

The Vega10 MMHUB segment0 base is `0x1a000` dwords. Matching
[offsets](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/mmhub/mmhub_1_0_offset.h)
and [fields](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/mmhub/mmhub_1_0_sh_mask.h)
give this supported subset:

| BAR5 byte offset | VM_CONTEXT0 register | Supported interpretation |
| --- | --- | --- |
| `0x69b00` | CNTL | Enable bit only; depth/block size/fault policies zero |
| `0x69cac`, `0x69cb0` | PAGE_TABLE_BASE_ADDR_LO32/HI32 | 48-bit, 4 KiB-aligned root address plus valid/system/snoop bits |
| `0x69d2c`, `0x69d30` | PAGE_TABLE_START_ADDR_LO32/HI32 | 36-bit first logical page |
| `0x69dac`, `0x69db0` | PAGE_TABLE_END_ADDR_LO32/HI32 | 36-bit last logical page, inclusive |

`amd_gpu_mmhub` starts with all seven registers unknown. Each becomes readable
after an explicit supported write; translation requires all seven to be known
and the context enabled. An invalid root entry fails before any table read.
System and snoop attributes are passed to the root-read backend. Unsupported
flags, non-4-KiB root alignment, multilevel tables and nonzero fault-policy
fields reject without changing state. These
are explicit model limits, not claims that the hardware lacks those features.

Translation derives a fresh flat-table configuration from the programmed
registers and invokes the existing GART walker. Output is unchanged on error.
The initial implementation had no translation cache or invalidation acknowledgment;
the later ENG0 subset below adds both through a backend callback. Default-page
fault handling, hardware fault reporting, other VMIDs and FB/AGP bypass remain unsupported.
The original driver's complete MMHUB initialization therefore remains unsupported.

The shared aperture adapter optionally binds this MMHUB backend. Its connected
regression now programs the table base and range through BAR5 rather than
injecting a `struct amd_gpu_gart` map. The queue's memory backend calls the same
MMHUB object. Standalone tests cover missing initialization, disabled context,
invalid PDE validity, direct/indexed agreement, high root-address bits,
permission failure, reversed ranges, last-page inclusion and the top of the
48-bit address space. This does not attach the GPU to WHP or advance the
original guest past the unresolved strap read.

| Matching source | SHA-256 |
| --- | --- |
| mmhub_v1_0.c | `0d4d6e13605251230f9e23b68273d1e3a3cc1da0f860dd36404e6ce5f7c0a7a1` |
| mmhub_1_0_offset.h | `671a8e556ec48f1ba071c0ebf787f82f029e80ca55ba2becf5837d68dd4f570f` |
| mmhub_1_0_sh_mask.h | `4826c68e3e7699f1ac7f0e7b07a67b14e54387630f0a37174798bdd11da53fe4` |

## Shared VRAM and system-memory DMA backend

The matching
[amdgpu_ttm_tt_pde_flags](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_ttm.c)
sets the system bit for TT-backed tables and snoop for cached backing; cached
VRAM may also carry snoop. `gmc_v9_0_gart_init` can allocate an APU's GART in
system RAM when reserved VRAM is absent. MMHUB root reads now carry the decoded
system/snoop attributes to the owner instead of restricting roots to VRAM.

`amd_gpu_memory` supplies explicit physical VRAM and system-RAM windows with
caller-owned backing. Identical numerical addresses in these spaces are
distinct unless the caller intentionally supplies shared backing. Root PDE
system flags select the table-read space; leaf PTE system flags independently
select the data space. No missing window or out-of-window address falls back
to the other space, and neither window includes implicit MMIO handling.

Leaf mappings currently require `MTYPE_UC=3`, as defined by the matching
[vega10_enum.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/vega10_enum.h).
Type zero is NC, not UC. The backend rejects other types rather than claiming
to implement their cache policies. Earlier packet-only fixtures using type
zero remain synthetic callback tests; the connected BAR/MMHUB test now uses
UC PTEs and this reusable backend.

The implementation is synchronous and maintains no private GPU data cache. CPU
access and GPU access must share the same backing bytes, making snooped UC
operations coherent in this functional model. The owner must serialize access
and preserve object/backing lifetimes. This does not model a physical cache,
IOMMU, concurrent memory ordering, hardware timing or a hardware trust boundary.
Windows guest-RAM attachment is still future work; component backing is not
evidence that the original guest has initialized GPU memory.

Regression coverage distinguishes VRAM/system destinations at identical
addresses, reads a snooped system-memory root, executes an SDMA copy between
spaces followed by a real fence, and rejects cache types, permissions, absent
windows, out-of-window addresses and page-crossing requests. The linked BAR
test now uses this backend for command fetch, fill, fence and pointer writeback,
retaining its partial-write fault and PCI bus-master gating checks.

| Matching source | SHA-256 |
| --- | --- |
| amdgpu_ttm.c | `77ec30382dbf525a79f6b93fb1e2bd2c1d3814c285811d3ab82c2b3b9ca702f1` |
| vega10_enum.h | `cb4d03b3ee3fa28a240434f8742434facafb9b670f3dec9b49c1295a4d70a83d` |

## SDMA register-write execution

The matching `sdma_v4_0_ring_emit_wreg` emits opcode 14 with byte-enable `0xf`,
then the register dword index and its 32-bit value. The matching Vega10 packet
header defines an 18-bit register index and byte-enable in header bits 31:28.
`amd_sdma` now supports exactly this full-width form. It converts the register
index to a byte address and calls an explicitly supplied register backend.
Other byte enables, suboperations, reserved fields and out-of-range indices
remain unsupported. Callback rejection stops the stream with the host diagnostic
`AMD_SDMA_REGISTER`; it neither consumes that packet nor executes later fences.

The memory backend and register backend have separate contexts. Ring execution
preserves the authorized register backend while retaining its memory-write
guards. Indirect-buffer execution does not inherit register-write permission.
The original driver documents an SRBM-write interrupt for nonprivileged command
buffers, but this implementation does not yet model that hardware interrupt or
the complete privilege mechanism. Its root-stream callback is an explicit
owner grant; it is not a claim that VMID zero alone implies privilege.

Binding MMHUB to the shared aperture adapter installs a restricted register
backend for that queue. It accepts only registers supported by the MMHUB model;
it cannot change its own queue state or the NBIO doorbell gates. Existing
register callbacks are rejected rather than overwritten. Binding supplies no
new successful default responses, and no handler means SRBM_WRITE is unsupported.

The connected regression programs a smaller MMHUB range through BAR5, then runs
an SRBM_WRITE packet that expands it. The following fence and RPTR writeback
reach the newly enabled page. A subsequent cross-page permission failure retires
the completed prefix only, preserves actual earlier writes and
suppresses the later fence. Standalone tests check dword-to-byte conversion,
the register-index limit, truncation, byte-enable rejection, absent/rejecting
callbacks and lack of inherited privilege inside an IB. This remains component
execution; complete VM flush, polling, interrupts and guest initialization are
not established.

## Pending SDMA comparison polls

The original `sdma_v4_0_wait_reg_mem` emits equality POLL_REGMEM packets with
retry count `0xfff`. Memory addresses are 64-bit byte addresses; register
addresses are already converted to bytes by the emitter, unlike SRBM_WRITE's
dword register index. The matching generated header defines a 16-bit interval,
12-bit retry field, comparison function, memory selector and separate HDP flag.

AMD's published OSS4
[WriteWaitEventSet](https://github.com/GPUOpen-Drivers/pal/blob/40af910391fb8c287cb37bf520c41310bf88d405/src/core/hw/ossip/oss4/oss4DmaCmdBuffer.cpp)
documents `0xfff` as infinite retry and interval `0xa` as 160 clocks. The executor
supports ordinary root-stream comparison polls with infinite retry and a
nonzero interval. It compares masked observed data with the reference; references
with bits outside the mask are explicitly unsupported. HDP operations,
unconditional/reserved comparisons, finite-retry timeout behavior and indirect-buffer polls remain
unsupported. In particular the older/newer gem5 paths that skip register polling
are not used as successful implementations.

A mismatch returns `AMD_SDMA_WAIT` without setting the stop latch or consuming
the poll. The pending record retains the packet, its logical position and the
last attempted poll time. The owner advances explicit encoded interval units
through `amd_sdma_advance_poll_ticks`; there is no automatic wall-clock advance
or assumed WHP/GPU frequency mapping. Calls before the interval expires do not
read the polled target again. Once eligible, another real read determines whether
execution may continue. Infinite retry does not fabricate timeout completion.
Clock overflow is rejected rather than wrapped.

The resumed graphics implementation adds unsigned less-than, less-or-equal,
not-equal, greater-or-equal and greater-than predicates alongside equality.
The matching kernel's `vega10_sdma_pkt_open.h` defines the three-bit function
field at bits 30:28 and memory selector at bit 31.
AMD's published [SDMA model, pollRegMemFunc](https://github.com/gem5/gem5/blob/795b456636e6cc2f13a858a87e9928ae90ec27b9/src/dev/amdgpu/sdma_engine.cc#L1031)
defines functions 1 through 6 in that order (equality is 3). This is published
model evidence, not a matching Gumboz hardware observation. Only its predicate
definitions are used; its skipped register-poll path and finite-timeout behavior
are not adopted. The existing masked-read contract, infinite retry, explicit
interval clock and error handling remain in force. Function 0 remains unsupported
because unconditional completion and target-read side effects are outside this
scope; function 7 is reserved. No GPU reset behavior or interrupt is added.

`test_amd_sdma_poll.c` covers all six predicates on memory and register targets,
an independent less/equal/greater truth table across the unsigned sign boundary,
zero masks, deferred reads, real fence writes, persistent errors and ring RPTR
writeback without prefix replay. `test_amd_gpu_memory.c` additionally waits on
GART-mapped system RAM, observes a CPU-side change, and writes a fence into a
different VRAM mapping. Removing read permission stops that stream without a
fence. Reinitializing a host executor clears its pending state; that test does
not assert physical GPU reset semantics.

Ring service preserves this pending state and advances RPTR only over completed
prefix packets, including actual pointer writeback. It resumes at the poll rather
than replaying prior memory or register writes. Changed in-flight poll contents,
wrong resume position or disappearance of pending work fail explicitly. Memory
and register read failures still stop the stream and suppress later fences.
Indirect-buffer polls reject because suspended child execution is not yet modeled;
silently replaying an IB's earlier side effects would be incorrect.

The shared aperture binding supplies polling reads only from its real MMHUB
backend. Its connected regression begins with a false MMHUB condition, changes
that register through BAR5, verifies the retry delay, and then executes the
existing register-write/fill/fence sequence. Standalone tests cover memory and
register observations, mask handling, prefix non-replay, deferred fences,
repeated indefinite waits, truncation, unsupported forms, read errors and clock
overflow. These tests do not demonstrate complete VM flushing: TLB invalidation,
HDP flush, hardware fault interrupts and original guest initialization remain
unfinished.

## VMID-zero invalidation with observable cache eviction

The matching `gmc_v9_0_get_invalidate_req(0, 0)` selects VMID zero, flush type
zero, L2 PTE/PDE0/PDE1/PDE2 invalidation and L1 PTE invalidation, without clearing
fault status. Matching MMHUB fields encode this as `0x007c0001`.
`gmc_v9_0_emit_flush_gpu_tlb` writes the request and waits on bit zero of the
corresponding acknowledgment. At MMHUB segment0 base `0x1a000`, ENG0 REQ is
BAR5 byte offset `0x69b8c` and ENG0 ACK is `0x69bd4`.
The 18 request banks extend through `0x69bd0`, and the 18 acknowledgment
banks through `0x69c18`, each at a four-byte stride. The model decodes all
18 banks with independent completion knowledge and a shared VMID-zero cache.
Unaligned accesses and addresses outside each bank range reject.

The matching
[amdgpu_gmc_allocate_vm_inv_eng](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_gmc.c)
allocates engines dynamically from bitmap `0x1fff3`; engines 2 and 3 are
reserved for firmware and engine 17 for GART flushes. SDMA must not be assumed
to receive engine zero. These are source-derived allocation rules, not an
observed engine assignment from the original guest.

The MMHUB model accepts this exact request only when an invalidation callback
is installed. It calls that backend and exposes completion only after the
callback succeeds. Missing/rejecting callbacks and unsupported VMIDs, flush
types or flag combinations reject without manufacturing a new acknowledgment.
Every accepted request invokes the backend, including repeated requests after
an earlier acknowledgment. Requests complete synchronously; concurrent engines
and outstanding asynchronous requests are not modeled.

The ACK register also contains a semaphore bit whose lifecycle has not been
established. Full register reads remain unsupported, even after completion.
`amd_gpu_mmhub_poll` permits an internal SDMA poll of the known VMID-zero bit
only, after a successful request. Masks requesting semaphore or other context
bits reject. This preserves the distinction between knowing one observed bit
and inventing a complete 32-bit register value. The optional masked-register
callback takes precedence over full-register polling reads.

`amd_gpu_memory` supplies the invalidation callback and an optional one-entry
functional translation cache. The cache defaults off and is not a claim about
physical cache geometry or replacement policy. When enabled, its key includes
the virtual page, access permission requested and current context registers.
It stores only successful supported translations; each hit still checks page
and backing-window bounds. Invalidation discards the entry before returning
success. This cache holds translations, not data: UC memory behavior and
CPU-shared data backing remain as documented above.

The permanent invalidation regression proves a stale PTE mapping is reused
before invalidation, executes a real SRBM request and masked acknowledgment
poll, then verifies a following SDMA copy/fence uses the replacement mapping.
It repeats the stale-map/invalidate sequence to detect reuse of an old ACK,
checks rejected callbacks/requests, unknown ACK bits and read-cache permission
isolation. It also changes a cached mapping and checks eviction through each
of the 18 banks, verifies that completion does not appear in untouched banks,
and rejects unaligned/out-of-range accesses. The full BAR binding uses the
same MMHUB masked-poll handler.

This is a VMID-zero component milestone, not complete original-driver VM
flushing. The Raven2 semaphore acquire/release path,
other VMIDs, HDP synchronization, fault handling and integrated GPU initialization
remain unsupported. No semaphore or hardware-security behavior is inferred from
the passing cache test.

## ATOM data-table contract (inventory)

`python tools/inspect_atom_rom.py` reads both hash-pinned original ROMs and
writes `logs/stock-atom-inventory.json`. Table layouts are taken from
[atomfirmware.h at kernel commit f1167629f209](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/atomfirmware.h),
matching the commit suffix of the installed kernel release. This is source
correlation, not a reproduced source-to-binary build.

Both ROMs have ATOM ROM-header revision 2.2 and master-data revision 2.1.
The inventory records all 35 master slots, including absent tables, and hashes
each present table. It decodes selected fields only for recognized revisions;
unknown child revisions retain raw metadata rather than borrowing another layout.
Bounds checks cover headers, table extents, and display-path arrays. Record
offsets inside paths are reported, not traversed or semantically validated.

| Table | Revision | 15d8/c1 | 15dd/c4 |
| --- | --- | --- | --- |
| Firmware info | 3.1 | 72 bytes at `0x9538` | Identical table |
| Integrated system info | 1.11 | 1024 bytes at `0x98ec` | Identical table |
| Display object info | 1.4 | 173 bytes, five paths | 141 bytes, four paths |
| Display engine info | 4.2 | 56 bytes at `0xa28c` | Identical contents at `0xa26c` |

The firmware-info fields record boot SCLK/MCLK as 20,000 units of 10 kHz and
scratch-register start as dword index `0x4c`. Integrated-system info records memory
type code 26 and two UMA channels. These are preserved ROM values, not verified
runtime clocks, fitted memory, or initialized register contents. Platform firmware
may adjust data at runtime; those changes have not been observed here.

The differing display-path arrays are concrete evidence that the two bundled ROMs
must not be treated as interchangeable board topologies. PCI identity remains
unselected. The next graphics work must trace these tables through the original
driver's probe and initialization path, then implement the corresponding hardware.
Parsing these tables does not execute ATOM commands, initialize a GPU, or establish
a functioning framebuffer. Unit tests cover malformed offsets/revisions, truncated
path arrays, preserved input hashes, and both original table inventories.

The pinned [amdgpu_get_bios implementation](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_bios.c)
tries ATRM, ACPI VFCT, the VRAM BAR, ROM BAR, ASIC ROM access, disabled-ROM
access, then platform BIOS. Its VRAM helper copies 256 KiB from BAR0's start
and validates the ATOM image; an APU is not excluded by its discrete-card
needs-post check. A zero-length BAR0 resource rejects that path. This order
must inform BIOS placement and BAR modeling rather than assuming an option-ROM
BAR is the only input. The same source's SOC15 ROM-register helper explicitly
declines APUs because their VBIOS is part of system firmware.

The pinned [ATOM firmware helper](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_atomfirmware.c)
loads its scratch-register base from the firmware-info field decoded above.
These source paths identify concrete future device contracts; they have not
yet been observed executing against a virtual AMD GPU.

## Raven2 display-clock command dependency

The matching kernel's
[amdgpu_dm.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/display/amdgpu_dm/amdgpu_dm.c)
assigns `adev->external_rev_id` to DC's `asic_id.hw_internal_rev`, and assigns
the PCI revision separately to `pci_revision_id`. The DC field name must not
be interpreted as the raw NBIO internal-revision nibble.
[dal_asic_id.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/display/include/dal_asic_id.h)
classifies Raven2 using the converted revision range starting at `0x81`.
It also names five Pollock PCI revisions (`94`, `95`, `e9`, `ea`, `eb`), which
does not establish the exact Gumboz SKU's revision or full strap value.

For the Raven2 branch,
[clk_mgr.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/display/dc/clk_mgr/clk_mgr.c)
calls `rv2_clk_mgr_construct`. The
[RV2 constructor](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/display/dc/clk_mgr/dcn10/rv2_clk_mgr.c)
first uses RV1 construction, then replaces the display-clock and reference-clock
callbacks with `dce112_set_dispclk` and `dce112_set_dprefclk`. Those
[callbacks](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/display/dc/clk_mgr/dce112/dce112_clk_mgr.c)
call the BIOS `set_dce_clock` interface. The
[command-table wrapper](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/display/dc/bios/command_table2.c)
selects parameter revision 1 and executes `setdceclock`, converting clock units
between kHz and 10 kHz. Thus a Raven2 display model must account for the original
ATOM command's hardware operations, not just expose clock data or acknowledge
SMU messages. This is a source-derived dependency, not a guest execution trace.

The inventory now reads the ROM header's command-master offset at byte 30,
requires the version 2.1 master layout (81 slots, 166 bytes), and records each
present command's extent, revision and SHA-256. It preserves absent entries,
rejects truncated six-byte command headers and out-of-bounds tables, and retains
unknown child revisions as metadata. It does not interpret bytecode, validate
branch/call targets, or infer register values from table presence.

Both preserved ROMs contain 38 nonzero command slots. Their `setdceclock` is
revision 2.1, 525 bytes, at `0xd078` in the 15d8/c1 ROM and `0xcfc0` in the
15dd/c4 ROM. Both hash to
`f6fc1b5a4a677c3f35184595de755d121d016e94391224661ad72e10ace235cf`.
The pixel-clock, transmitter-control and AUX-transaction commands also have
matching hashes across these ROMs; this does not make their display topologies
interchangeable. The next command-level investigation can trace these common
bytes through the original ATOM interpreter while leaving ROM selection unset.

Additional pinned-source SHA-256 values:

| File | SHA-256 |
| --- | --- |
| amdgpu_dm.c | `6e0ceda3625fee4a9d563207202a7c51d585d38241fbd2d68a5f063d5f69c135` |
| dal_asic_id.h | `1279e126ef3f3ae5c1689e6ba25692f5a1c2b94f8c0a5bb58246c5c6931dfe86` |
| clk_mgr.c | `617378a4b0d2314c9412bf54d7a7fad6aa536d86c640faf79e26a6e68604075f` |
| rv1_clk_mgr.c | `32e6b7f476c4ff610913e284b2cfb0d7d1512d1dfcd500267a520d7da83ff34a` |
| rv2_clk_mgr.c | `21fecfc0092c8bba025aa216e9773bc803f742782f3d34ac4623d0e1b2f54757` |
| dce112_clk_mgr.c | `adc95fe315dfcde4a0574653143b67561fd1f92c4a5737998b1afe5a656b2cd0` |
| command_table2.c | `60679311246f8bd466f9d495c37852c3403e2c334d7ba95293b46a0ed18d5f16` |

Only host-side inspection tooling changed in this step. No GPU registers,
firmware responses, guest software or board-profile values changed. The WHP
probe remains blocked at `0xD10034BC` and the firmware at `0xFED80901`.

## Static control flow of the original clock command

`python tools/inspect_atom_control_flow.py` writes
`logs/stock-atom-clock-control-flow.json`. It decodes command-relative control
flow from entry offset six, follows both conditional edges, terminates a path
at EOT, and recursively inventories called tables. Loops are represented as
edges, not executed. It rejects unsupported opcodes, truncated operands, targets
outside the command or inside another instruction, and overlapping instructions.
This is a conservative syntactic graph: it does not prove branch feasibility,
clock values, register state, call-stack behavior or hardware completion.
Unreachable bytes are not interpreted as instructions. Supported encodings are
taken from the pinned original
[atom.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/atom.c)
and
[atom.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/atom.h).

Both ROMs produce identical decoded graphs: 116 instructions and four EOTs in
`setdceclock`, with two call sites targeting `cmd_function19`. That helper has
15 instructions, 84 bytes, and SHA-256
`07d01c593fa585633f60cf71a7e22cf1f0d373bd4431a284f4f5083cd1d3713d`.
The root also writes workspace register `0x48`, which the original interpreter
uses to change `reg_block`. Consequently, register operands in the report are
encoded indexes, not automatically resolved physical MMIO addresses.

The helper explicitly selects MMIO mode and uses register indexes zero and one
as an indexed transport. Its index constants are `0x1629b`, `0x16293` and
`0x16283`. With register block zero, the original interpreter's special handling
of writes to register zero shifts these constants left by two, producing byte
addresses `0x58a6c`, `0x58a4c` and `0x58a0c`. The helper clears the first target,
writes parameter data to the second and a request to the third, then polls the
first target's low byte for nonzero before reading the second back into parameter
space. This identifies a request/poll sequence; it does not establish valid
response values or permission to acknowledge a request without performing it.

The pinned
[amdgpu_atombios.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_atombios.c)
connects interpreter register callbacks to `RREG32/WREG32`. The NBIO offsets
define `MM_INDEX=0` and `MM_DATA=1` in dwords. The existing emulator only supports
the distinct INDEX2/DATA2 transport. A concrete next device requirement is therefore
the original INDEX/DATA transport, followed by evidence-backed behavior for the
selected targets. Supporting transport alone will not complete clock programming.

New source hashes: `atom.c`
`65d2cd0a32b832e7aa1fa539c7272298220d88d52b6dbd29e422877da8a8d82a`,
`atom.h` `b528d410d7aed2b7a1bd9559ef2dd7858e0d5158bcac39c703364b53d502c267`,
and `amdgpu_atombios.c`
`a4c802a5539e4fb9096468aae73e0f433d78b7283156378a4984c6b20916ccca`.
Permanent tests cover branch targets, loops, returns, ignored unreachable bytes,
operand widths, unsupported instructions, and both original ROM graphs.
No guest or device behavior changes in this investigation.

## Original INDEX/DATA register transport

The shared register model now supports BAR5 byte offsets `0`/`4` in addition to
INDEX2/DATA2 at `0x38`/`0x3c`. Each pair has independent selector state and reaches
the same register backend as direct accesses. The original ATOM interpreter
already shifts index-zero values into byte addresses; the device model does not
shift again. Registers at the selected addresses must still implement their own
behavior; no generic register-storage or successful-response fallback exists.

The pinned
[NBIO field definitions](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/nbio/nbio_7_0_sh_mask.h)
identify INDEX bit 31 as `MM_APER` and bits 30:0 as `MM_OFFSET`.
[amdgpu_device_mm_access](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_device.c)
sets bit 31 for VRAM transfers. This change supports only aligned register-mode
addresses; VRAM mode, MM_INDEX_HI, and indirect access to any of the four
transport registers remain explicitly unsupported. Unsupported index writes
preserve both selectors. Reset invalidates both selectors without asserting
physical reset values or changing backend device state.

Permanent tests verify pair independence, direct/indirect coherence, rejected
widths, unaligned selectors, VRAM-mode rejection, unknown targets, cross-pair
self-access rejection, reset, PCI memory-enable gating and BAR relocation.
The aperture test deliberately selects the original clock helper's `0x58a6c`
target and confirms accesses still fail: transport support does not supply
clock-request completion. The unknown strap at `0xD10034BC` and original firmware
blocker at `0xFED80901` remain unchanged.

## MP1 VBIOS clock mailbox contract

The matching
[rv1_clk_mgr_vbios_smu.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/display/dc/clk_mgr/dcn10/rv1_clk_mgr_vbios_smu.c)
identifies the original ATOM helper's three targets as MP1 C2PMSG registers.
The matching
[mp_9_0_offset.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/mp/mp_9_0_offset.h)
agrees with their offsets relative to the `0x16000`-dword MP1 segment.

| Byte address | Register | Observed source contract |
| --- | --- | --- |
| `0x58a0c` | C2PMSG_67 | Request trigger; 4 sets display clock, 5 sets reference clock |
| `0x58a4c` | C2PMSG_83 | Requested MHz before trigger; actual applied MHz after completion |
| `0x58a6c` | C2PMSG_91 | Guest clears to zero/busy, polls until nonzero; success is one |

The published caller sends clear, parameter, then request. It defines failure
codes `ff`, `fe`, `fd`, `fc`, but these constants do not by themselves establish
all conditions that produce those responses. Nor does the caller establish
physical clock quantization, reset values, timing or a complete SMU lifecycle.

`amd_clock_mailbox` implements this serialized sequence with initially unknown
register contents. Only zero response writes and requests 4/5 are supported.
A request requires a response clear and a fresh parameter write. This ordering
is an explicit supported-subset boundary, not a claim that silicon rejects all
other orderings. Request-register reads, other commands, nonzero guest response
writes and unaligned/unknown addresses reject without mutating mailbox state.
No hardware reset frequency or mailbox reset value is invented.

The owner must supply a synchronous clock backend. Its callback must apply the
change to the clock's consumers and return the actual MHz before the mailbox
publishes success. A missing or rejecting backend causes an unsupported host
access, preserving the mailbox, rather than generating a success or guessed
SMU error code. Callbacks must preserve backend state on rejection and must not
reenter the mailbox. Asynchronous requests and overlapping producers are outside
this subset. Reinitializing the mailbox does not reset the external clock backend.

Permanent tests use an explicitly synthetic backend with observable rate state
and rounding; they check actual-versus-requested values, repeated transactions,
missing/rejecting backends, rejection state preservation, and INDEX/DATA access.
The model is not attached to WHP and there is no production clock generator or
display timing consumer yet. These tests establish mailbox behavior, not a
working SMU, real clock programming or display output. The unresolved strap and
firmware boundaries remain unchanged.

Source SHA-256: `rv1_clk_mgr_vbios_smu.c`
`d252df5a503e3546b52ef735291f332f2e64ff01ed990ad394984953a19c9b5a`;
`mp_9_0_offset.h`
`87f000c8a08716f84943a2a9f973076d29003656b2d876e32a9a9aec0fb240f6`.

## DCN1 pixel-clock path and ROM-dependent helper

The pinned
[dcn10_resource.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/display/dc/dcn10/dcn10_resource.c)
uses `dce112_clk_src_construct`. Its function table in
[dce_clock_source.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/display/dc/dce/dce_clock_source.c)
selects `dce112_program_pix_clk`, which calls the original BIOS `set_pixel_clock`
interface. The later DCN3 direct-programming branch in the same file must not be
substituted for this DCN1 path. A reference-frequency variable alone does not
provide a functioning pixel clock or scanout.

`python tools/inspect_atom_control_flow.py --command setpixelclock` now
records this command's potential call graph separately in
`logs/stock-atom-pixel-clock-control-flow.json`. The decoder adds the original
MUL32/DIV32 operand encodings and SWITCH case lists, including default fallthrough.
It still does not evaluate arithmetic, choose a branch, resolve dynamic register
bases or execute hardware accesses. Malformed cases and branch targets reject.

| Command | Decoded instruction locations | Potential callees |
| --- | --- | --- |
| setpixelclock | 304 | enablecrtc, setdceclock |
| enablecrtc | 17 | cmd_function20 |
| cmd_function20 | 20 | none |
| setdceclock | 116 | cmd_function19 |
| cmd_function19 | 15 | none |

Both ROMs have these counts and call edges, but their helper bytes differ.
In `cmd_function20`, the switch case `0xa0` reaches command offset `0x32`,
where an ADD to workspace `0x42` (the interpreter's data pointer) uses immediate
32 in the 15d8/c1 ROM and 30 in the 15dd/c4 ROM. Later instructions use the
selected data to set workspace `0x48`, the register-block base. This is a
concrete dependency difference; the static analysis does not establish which
runtime input takes this case or which ROM the Gumboz SKU requires.

Helper hashes are
`b959d4509b5212a478815204a01c41faac0c0c9b76938d1657f4be74f341f97d`
(15d8/c1) and
`8e10580c7e5cc8fbb9811cae425a1983f0a6e92d93879b82f0f2db2d96e9dc79`
(15dd/c4). Regression tests preserve the shared parent graphs and this differing
immediate rather than assuming that all called code is interchangeable.

The matching
[dce_clock_source.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/display/dc/dce/dce_clock_source.h)
lists four DCN1 DTO instances. Combining the pinned
[dcn_1_0_offset.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/dcn/dcn_1_0_offset.h)
segment-one indexes with the existing Vega10 segment base `0xc0` dwords gives
instance-zero byte offsets `0x500` (pixel-rate control), `0x504` (phase), and
`0x508` (modulo), with instance stride `0x10`. These establish register locations,
not reset contents, control-bit behavior or a verified timing model. Dynamic
ATOM register bases still need to be accounted for when interpreting accesses.

Pinned source SHA-256 values:

| File | SHA-256 |
| --- | --- |
| dcn10_resource.c | `c25a6690eb1ca93eefc7072e331da5ff89df73a0188dd8e549ae27583968e42e` |
| dce_clock_source.c | `bbb4615fe1ce4d6499abe43f46df85894843a719a567f821b37f28c7d924453e` |
| dce_clock_source.h | `cd1ff3e21a6740e1df348e671e8e62fdb86a20894f3dc4482c148db7a1c3e180` |
| dcn_1_0_offset.h | `7c650d2868b406d3a30eb71fd8c544ff68dcc64dcf6304e033f0c59de7c1d090` |

This step changes host inspection tooling only. The clock backend, WHP graphics
initialization and desktop remain unimplemented; firmware remains explicitly
blocked at the original ASF access.

## DTO timing implementation gate

[dcn1-timing-contract.json](dcn1-timing-contract.json) records the published
layout, source hashes, driver observations and unresolved runtime semantics.
Its 12 byte addresses, 28 per-instance control fields and eight phase/modulo
masks were checked against the pinned offset, mask and segment-base headers.
This is evidence for implementation, not an executable reset profile.

The newly inspected
[dcn_1_0_sh_mask.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/dcn/dcn_1_0_sh_mask.h)
defines more than an enable bit: pixel-source selection, DTO enable and
DS-disable, add/drop-pixel controls, a two-bit FIFO-error field and a 12-bit
error count. Field masks do not establish access permissions or error-lifecycle
behavior. Returning a complete control word from only a stored enable bit would
invent the remaining state. Reset, reserved-bit read behavior, latching and
error clear/update rules remain unresolved.

The driver callback `get_pixel_clk_frequency_100hz` returns **100-Hz units**,
despite naming its output variable `pixel_clk_khz`. Its usual path returns
PHASE divided by 100, relying on a VBIOS agreement that MODULO equals DPREFCLK.
The vblank-alignment path instead computes
`floor(PHASE * dprefclk_khz * 10 / MODULO)`, with a software zero-divisor guard.
For illustration, phase 148,500,000, modulo 600,000,000 and reference 600,000 kHz
produce 1,485,000 units of 100 Hz, or 148.5 MHz. These are illustrative inputs,
not selected Gumboz clock values. The software guard does not establish what
physical hardware does when MODULO is zero.

The disable/write/enable sequence in `dcn20_override_dp_pix_clk` belongs to the
DCN2 function table. DCN1's `dce112_clk_src_funcs` does not install that override.
Consequently it is not sufficient evidence for DCN1's phase-latching or update
timing. A timing backend must establish these semantics and connect reference
clock changes to an observable timing consumer before a mailbox completion can
support a display claim. No pixel-clock backend was added based on the incomplete
contract in this step; no device behavior or guest boot result changed.

## Additional primary-source PCI assignment

AMD's [55772-A1 revision 3.08](https://docs.amd.com/v/u/en-US/55772-A1-PUB_3.08),
table 13 on page 34, assigns `1002:15D8` to the Model 2Xh internal GPU.
The hardware manifest now records that family-level assignment separately from
the unresolved exact board profile. It does not supply a raw NBIO strap, PCI
revision, or SKU-specific ROM selection. The probe's unknown-strap rejection
therefore remains necessary. Source PDF/archive hashes are preserved in the
manifest; no virtual device values changed.
