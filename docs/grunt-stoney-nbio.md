# Grunt/Stoney NBIO v6.1 capability

CrOS-Box now models the independently documented portion of the Stoney NBIO
register window.  The register offsets and writable masks are taken from the
ChromiumOS kernel's generated `nbio_6_1_offset.h` and `nbio_6_1_sh_mask.h` at
commit `673c07c063fb4fc7d50078ba337e5acd7efca18c`.

Implemented state transitions:

* `RCC_PF_0_0_RCC_CONFIG_MEMSIZE` reports the configured backing size and is
  read-only.
* `BIF_FB_EN` preserves the independent framebuffer read/write enable bits.
* `INTERRUPT_CNTL` applies the generated writable-field mask, and
  `INTERRUPT_CNTL2` stores the IH dummy-read address.
* `BIF_SDMA0_DOORBELL_RANGE`, `BIF_SDMA1_DOORBELL_RANGE`, and
  `BIF_IH_DOORBELL_RANGE` preserve only their documented offset and size
  fields.

Accesses must be aligned 32-bit MMIO operations. Unknown offsets, invalid
widths, and writes to read-only state fail without changing state.

`RCC_DEV0_EPF0_STRAP0` remains an explicit stop. Its field layout is public,
but the raw board value is still hardware evidence rather than a safe default.
This model therefore does not claim Stoney AMDGPU initialization or DRM
availability. The focused regression test covers masking, read-only behavior,
alignment, state persistence, and the preserved strap stop.

The Stoney PCI profile now routes enabled BAR2 accesses to this NBIO model and
the documented DCP0 subset in BAR0.
BAR0 and BAR5 remain range-valid PCI resources but return an explicit failure
until their engine/display contracts are separately established.

## Opt-in Windows guest profile

The Windows WHP runtime exposes this documented PCI geometry through the
`--stoney-gpu-probe` diagnostic profile. It publishes Stoney at PCI `00:01.0`
(`1002:98e4`) with BAR0 at `0xe0000000` (256 MiB), BAR2 at `0xf0000000`
(8 MiB), and BAR5 at `0xf0d00000` (256 KiB). PCI configuration accesses and
MMIO are routed through the same Stoney device model used by the host-side
tests, so command/memory-enable state and unsupported accesses are not
bypassed.

This is an integration and tracing path, not a claim that an unchanged Grunt
guest initializes AMDGPU. `RCC_DEV0_EPF0_STRAP0`, engine readiness, firmware
execution, VRAM scanout, and DRM remain explicit boundaries. A guest run must
record the first unsupported operation rather than treating PCI enumeration as
driver success.

The newer [Beta 16883.23 original-kernel trace](grunt-16883.23-amdgpu-probe.md)
records the first boundary: after the original driver attaches to `1002:98e4`
and enumerates its IP blocks, it writes index `0xc0014044` at BAR5+`0x600` and
reads the unsupported data register at BAR5+`0x604`. This is before the
separately unresolved `RCC_DEV0_EPF0_STRAP0` access. No indexed value was
supplied; AMDGPU initialization and DRM availability remain unverified.

When this profile is active, the runtime binds the SDMA-v3 ring executor to
the guest's actual RAM. A documented ring-pointer write can therefore fetch
supported packets, update guest memory, and publish RPTR writeback. TRAP
packets still fail unless a separately configured IH route exists; the runtime
does not synthesize an interrupt or report completion for an unsupported trap.

The reusable PCI model now also exposes an explicit `amd_stoney_pci_bind_ih`
boundary. An owner may provide IH ring geometry, event metadata, DMA callbacks,
and an interrupt-delivery callback; the model then connects SDMA-v3 TRAP to the
existing cz_ih encoder/controller and requires an acknowledgement before
rearming. The PCI integration test exercises vector DMA, WPTR writeback,
delivery, and acknowledgement. No physical IH ring size, interrupt line, or
reset value is inferred for the Grunt guest.

## VBIOS and firmware boundary

The pinned AMDGPU BIOS helper (`downloads/zork-kernel-amdgpu_bios.c`) follows
the APU path: the VBIOS is obtained through platform firmware's ACPI VFCT data.
The Stoney kernel inventory confirms the eight matching
`amdgpu/stoney_*.bin` records in the guest image. The recovery updater also
contains validated Grunt-family AP option ROMs, including a Liara ROM. No
original Liara/Grunt VFCT table has been recovered. The opt-in runtime can
publish a generated source-shaped VFCT from an explicitly supplied ROM, but
does not claim the physical table or firmware-backed initialization.

The Liara ROM's PCIR device ID is `1002:98e0`, while the guest-visible Stoney
ID and the public Liara hardware report use `1002:98e4`. This mismatch alone
does not disqualify the ROM: coreboot's VFCT builder sets the VFCT image
record's PCI identity from the enumerated endpoint, then copies the ROM as a
separate payload. The exact Liara recovery ROM is therefore a candidate for a
source-shaped VFCT record, not proof of the original table. See
[the recovery ROM inventory](stoney-recovery-rom-inventory.md).

This does not remove the earlier guest stop: the probe reads the unresolved
Stoney fuse before requesting the VBIOS. The VFCT candidate cannot move that
boundary. The device model still does not synthesize a fuse, SMU-ready
response, or engine state.

The Windows diagnostic runtime now accepts an opt-in `--stoney-fuse N` (where
`N` is the externally established four-bit field value) with
`--stoney-gpu-probe`. It routes only index `0xc0014044` through the existing
PCIe-indirect owner callback and returns the field in bits 12:9. The default
profile installs no callback and still stops at the unsupported read; the
option is an evidence-injection hook for a future board report, not a default
or a claim that Grunt's fuse value is known.

Sources:

* [ChromiumOS `nbio_6_1.c`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/amdgpu/nbio_v6_1.c)
* [Generated offsets](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/include/asic_reg/nbio/nbio_6_1_offset.h)
* [Generated masks](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/include/asic_reg/nbio/nbio_6_1_sh_mask.h)

## Stoney IP-block boundary

The matching ChromiumOS `vi.c` source registers Stoney with `gmc_v8_0`,
`cz_ih`, `gfx_v8_1`, `sdma_v3_0`, `dce_v11_0`, `uvd_v6_2`, and `vce_v3_4`.
Those generations are distinct from the Raven/SOC15 SDMA-v4 and DCE models
used by the Gumboz experiments.  CrOS-Box therefore does not route Stoney
guest accesses into those unrelated models.  The current Stoney implementation
ends at the PCI/BAR2/NBIO contract.  A host-side SDMA-v3 packet gate now
implements the source-backed `SDMA0_CNTL.TRAP_ENABLE` behavior and delegates
actual packet memory effects and event delivery to explicit existing backends;
SDMA-v3 MMIO offsets, `cz_ih` metadata, and DCE-v11 behavior remain separate
guest-integration tasks.

Source: [ChromiumOS `vi.c` Stoney IP registration](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/amdgpu/vi.c)

The DCE-v11 DCP0 surface-control subset is also modeled independently:
`GRPH_ENABLE`, primary surface address/high address, pitch, and page-flip
interrupt mask.  The six HPD0-HPD5 status/control pairs are additionally modeled with
documented read-only status, persistent polarity/enable fields, and write-one-
to-clear ACK bits. Their offsets and masks come from the public generated
`dce_11_0_d.h` and `dce_11_0_sh_mask.h` definitions.  This does not provide
timing, connector detection, ATOMBIOS programming, VRAM scanout, or a DRM
device; those remain unimplemented and guest integration is not claimed.

Sources: [DCE-v11 offsets](https://raw.githubusercontent.com/torvalds/linux/master/drivers/gpu/drm/amd/include/asic_reg/dce/dce_11_0_d.h),
[DCE-v11 masks](https://raw.githubusercontent.com/torvalds/linux/master/drivers/gpu/drm/amd/include/asic_reg/dce/dce_11_0_sh_mask.h)

The DCE-v11 model now also retains the documented DCP0/CRTC0 timing and
master-control subset: horizontal/vertical totals, blanking and sync pairs,
`CRTC_CONTROL`, `CRTC_MASTER_EN`, and a read-only status boundary. Generated
14-bit timing masks and the one-bit master controls are enforced; status is not
invented and remains zero until a real timing engine is implemented. This is
configuration-state infrastructure, not a claim of scanout, vblank, or DRM.

The DCP0 `GRPH_CONTROL` register is also retained with its generated field
layout. It is a configuration register only; no pixel fetch or format conversion
is implied until a documented memory/scanout backend is attached.
The DCP0 `GRPH_UPDATE` register is now retained with its generated pending/taken,
lock, and update-policy mask. It records guest configuration writes but does not
claim that a display update was taken or that a frame was scanned out.

Sources: [DCE-v11 register offsets](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/include/asic_reg/dce/dce_11_0_d.h),
[DCE-v11 register masks](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/include/asic_reg/dce/dce_11_0_sh_mask.h)

The eight Stoney firmware records embedded in the pinned Grunt KERN-A image
are represented by `amd_stoney_firmware`. The manifest checks the exact public
firmware path, byte length, and SHA-256 identity before a future engine loader
may accept a payload. It intentionally does not load or execute firmware and
does not imply AMDGPU initialization.
Each record explicitly carries the evidence-backed `embedded_in_kern_a` source
flag; ROOT-A presence is not inferred from the kernel's broad module metadata.

The manifest now also exposes bounded payload staging. Given a known firmware
name and exact manifest size, it performs one owner-supplied memory write and
propagates destination/DMA failure without claiming partial success. This models
payload movement only; microcode execution and engine-ready state remain
unsupported.
Before staging, the model now hashes the supplied bytes with a portable
SHA-256 implementation and requires an exact match to the pinned KERN-A
payload. The regression test validates the preserved `stoney_sdma` blob and
rejects a one-byte mutation; this is payload-integrity validation, not firmware
execution or proof of AMDGPU initialization.
The verifier also checks the documented `common_firmware_header` geometry
(`size_bytes`, header length, payload offset, and payload bounds) before any
staging write. The pinned `sdma_v3_0.c` source uses this header through
`amdgpu_ucode_validate`; no undocumented engine-ready register is inferred.
The metadata reader exposes the validated image size, header size, ucode
version, header major/minor version, and payload range used by the pinned
driver. These fields are inspection state only and do not imply that the SMU
accepted or executed the image.
The firmware model also exposes `stage_ucode`, which copies only the
`ucode_array_offset_bytes`/`ucode_size_bytes` range selected by the validated
header. This matches the pinned `amdgpu_ucode_init_single_fw` extraction step;
it does not start or execute the microcode.
The profile records the pinned loader policy as `AMDGPU_FW_LOAD_SMU` for
Stoney. Consequently, staged bytes remain an SMU handoff input; the model does
not claim that the host directly executes them or that an engine-ready state
has been reached.
`stage_for_load_type` now applies that policy explicitly and selects the
validated `ucode_array` payload for the SMU handoff, preventing callers from
mistakenly staging the container header as executable firmware.

The Stoney BAR0 model now exposes only the source-backed `SDMA0_CNTL` register
at dword offset `0x001c`. Its two implemented fields are `TRAP_ENABLE` and
`UTC_L1_ENABLE`; ring pointers, cache controls, and packet execution remain
explicitly unsupported until their complete state effects are modeled.
The documented `SDMA0_GFX_RB_CNTL`, `GFX_RB_RPTR`, `GFX_RB_WPTR`, and
`GFX_IB_CNTL` registers are now also persistent, masked register state. Their
DMA fetch, writeback timer, interrupt, and packet effects remain unsupported;
register persistence is not guest SDMA execution.
The ring base and RPTR writeback address registers are likewise retained with
their documented alignment rule; no host memory is touched by these writes.
The host-side service test also submits a documented TRAP packet through this
ring and observes the existing trap callback plus RPTR advancement. This is
component-level event delivery only; no Stoney guest IH routing or DRM claim
follows.
The same test enables documented RPTR writeback and verifies the four-byte
consumer pointer in system memory; a failed writeback remains an explicit DMA
failure rather than being treated as completed work.
It also verifies that a ring TRAP is rejected before callback delivery when
`TRAP_ENABLE` is clear, without latching a false engine stop.

The Stoney SDMA-v3 interrupt route is now represented separately from the
SDMA-v4.1/SOC15 bridge.  The pinned `cz_ih.c` decoder uses the legacy client
ID 0 and decodes source ID from the low byte of the first IH dword; pinned
`sdma_v3_0.c` registers `VISLANDS30_IV_SRCID_SDMA_TRAP` (`0xe0`) and consumes
the ring ID as SDMA instance/queue metadata.  `amd_stoney_sdma_ih_bridge`
publishes those fields through the existing real DMA/IH controller, preserves
masking, pending-entry, acknowledgement, and delivery failures, and requires
the owner to supply the ring ID.  This is a source-backed component capability;
it does not claim guest Stoney AMDGPU initialization or DRM availability.

Sources: [Stoney IH decoder](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/amdgpu/cz_ih.c),
[Stoney SDMA IRQ registration](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/amdgpu/sdma_v3_0.c),
[VI Islands 3.0 source IDs](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/include/ivsrcid/ivsrcid_vislands30.h)

`amd_stoney_sdma_attach_ih` now connects that bridge to the configured SDMA
ring executor. A TRAP packet therefore has an end-to-end component path:
packet fetch/execution, legacy Stoney IH vector DMA, interrupt delivery, and
consumer acknowledgement. The integration test uses real backing memory and
checks the published client/source fields; it remains host-side evidence and
does not imply that an unchanged Grunt guest has initialized AMDGPU.

The source-generated OSS 3.0 register definitions now also have a separate
`amd_stoney_ih` state model. It preserves the IH ring-control, base, RPTR, WPTR,
writeback-address, IH control, and VMID-LUT fields. Writes enforce the published
masks and alignment rules; `WPTR_OVERFLOW_CLEAR` performs its documented
write-one-to-clear operation on the overflow status bit. Unknown widths and
offsets remain explicit failures. This is register/state evidence only: it does
not synthesize interrupt vectors, timestamps, or a guest DRM device.

Sources: [OSS 3.0 offsets](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/include/asic_reg/oss/oss_3_0_d.h),
[OSS 3.0 masks](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/include/asic_reg/oss/oss_3_0_sh_mask.h)

## Stoney SMU mailbox transport

The Stoney SMU register model is exposed in the non-prefetchable BAR5 register
aperture, not in the BAR0 framebuffer/SDMA aperture.  It implements the
source-defined `SMC_IND_INDEX`, `SMC_IND_ACCESS_CNTL`, `SMC_MESSAGE_0`,
`SMC_RESP_0`, and `SMC_MSG_ARG_0` dword transports.  Index and access state are
retained, the access value is limited to its documented low-byte field, and a
message write is accepted only when an owner-provided callback supplies the
response.  Reads of an unknown response and indexed data access remain explicit
failures; no default success or fabricated SMU state is returned.

The PCI profile exposes explicit `amd_stoney_pci_bind_smu` and
`amd_stoney_pci_bind_smu_index` owner hooks. Once a platform owner supplies
the documented mailbox or indexed-register behavior, BAR5 accesses reach the
same SMU state model used by the focused tests. Without those callbacks the
guest still observes an unsupported operation; the PCI layer does not invent
an SMU response or engine-ready state.

`SMC_IND_DATA` can be connected to an owner-supplied indexed-register backend.
The backend receives the exact 32-bit index from `SMC_IND_INDEX` and must apply
the read or write itself; absent or rejecting backends leave the access
unsupported. The index register follows the pinned full-width address mask, so
values are not rejected merely because they are not four-byte aligned. The
model still does not invent indexed-register contents or execute SMU firmware.

This separation avoids aliasing the same byte offsets as the SDMA register
block.  The callback boundary models the documented synchronous mailbox
contract, but does not execute firmware, complete a clock/power transition, or
claim AMDGPU initialization.  Tests cover message/argument ordering, response
publication, missing/rejecting callbacks, full-width indexed access, width, and
unsupported response writes.

Sources: [Stoney firmware load policy](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_ucode.c),
[KV SMU mailbox](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/kv_smc.c),
[SMU 7.0 offsets](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/smu/smu_7_0_0_d.h)

## VFCT image selection boundary

`amd_vfct_find_image` implements the documented Linux AMDGPU ACPI VFCT
selection contract as a validation helper. It checks the `VFCT` signature and
declared table length and ACPI checksum, walks the image records from
`VBIOSImageOffset`, matches
the device/function and vendor/device identity, prefers an exact bus match while
accepting a POST-time bus-number mismatch, bounds-checks each image, and
requires the selected payload to begin with the ATOM `55 aa`
signature. The image header is the published packed `0x1c`-byte
`VFCT_IMAGE_HEADER`, with `imageLength` at byte `0x18`; zero-length records are
rejected so malformed tables cannot stall traversal. The helper returns only a slice of caller-supplied bytes; it never
creates a VBIOS, fills missing firmware, or reports a match for a different
board.

The focused helper test covers matching and non-matching records, malformed
lengths, truncation, bad signatures, null inputs, and multiple image records.
It is separate from the runtime VFCT publisher described above: the helper
only searches supplied table bytes and never creates a table. Recovery AP
firmware supplies an unchanged Liara VBIOS candidate, but this does not remove
the unchanged-guest fuse boundary.

Sources: [AMDGPU VFCT parser](https://linux.googlesource.com/linux/kernel/git/torvalds/linux/+/2d5667b6c3d7adf0f8551bbac7c707fb87155611/drivers/gpu/drm/amd/amdgpu/amdgpu_bios.c),
[VFCT image layout](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/amd/include/atombios.h),
[independent packed-layout implementation](https://github.com/CL0utM4N/UnifiedRed/blob/main/UnifiedRed/kern_vbios.hpp)

The companion `amd_atom_bios_parse` helper now validates and indexes the
ATOM 2.2 header (including both Linux-accepted `ATOM` and byte-swapped `MOTA`
signatures), master data table, and master command table, including every
non-null table's bounds. It intentionally does not execute ATOM commands or
turn a syntactically valid ROM into a claim of working Stoney hardware. This
is the reusable ROM-validation step for the recovery VBIOS candidate after a
source-backed VFCT image is built.

## Grunt recovery firmware inventory

The preserved official Grunt recovery archive
`chromeos_16883.10.0_grunt_recovery_beta-channel_GruntMPKeys-v14.bin.zip`
(SHA-256
`beb77b2e7437436eef1c456c8b1d4aa93902a6bd57e8bd869d2d51971fe621df`) was
inspected read-only. Its kernel's `modules.builtin` identifies
`kernel/drivers/gpu/drm/amd/amdgpu/amdgpu.ko` as built in, and its built-in
module metadata advertises the Stoney firmware names. The unchanged ROOT-A
filesystem does not contain an `amdgpu/` firmware directory or the
`stoney_*.bin` payloads, however. The host-side Stoney manifest remains
validated separately from `logs/grunt-builtin-firmware`; those files are not
injected into the guest image. This distinguishes a built-in driver from an
early-available firmware payload and keeps the unchanged-guest boundary
explicit.

The first unchanged Grunt probe reached PCI BAR enumeration. BAR4's standard
all-ones size probe is modeled as persistent state: a full-width write of
`0xffffffff` returns the documented 256-byte I/O mask `0xffffff01`, and a
subsequent assignment restores the I/O base. This is PCI resource-discovery
behavior only; it does not imply that the guest has initialized the GPU.

The follow-up probe also exercises the PCI command register. The model accepts
the documented I/O-space, memory-space, and bus-master enable bits (including
the guest's `0x0003` I/O+memory transition) and rejects reserved bits. This
allows the unchanged driver to enable the device without manufacturing any
GPU MMIO or firmware state; the next unsupported access remains the real
Stoney initialization boundary.

The PCIe indirect data port also accepts an explicit owner callback through
`amd_stoney_pci_bind_pcie_backend`. The callback receives the exact selected
32-bit address and must provide the data (and optionally accept writes). No
default callback is installed, so an unverified Grunt fuse remains an explicit
guest-visible failure rather than an invented revision.

The next unchanged-guest access is source-correlated: the kernel's `vi_get_rev_id`
uses the NBIO 6.1 SOC15 PCIe indirect window to select
`ATI_REV_ID_FUSE_MACRO__ADDRESS` (`0xc0014044`), then reads the corresponding
data register and extracts bits 12:9. CrOS-Box now models the documented
BAR5 index write at `0x600` and keeps the data read explicitly unsupported,
because the Grunt-specific fuse value is not established. This advances the
guest to the exact evidence boundary without inventing a revision ID.

A read-only byte scan of the preserved 4.98-GB Grunt archive found one `VFCT`
sequence at byte offset `1709570270`, but it is ordinary filesystem text: its
declared table length (`0x41002020`) and image offset (`0x49002020`) are outside
the archive/table bounds. No valid VFCT table or `1002:98e4` VFCT image record
was recovered from this image. The archive's separate AP firmware option-ROM
payloads are inventoried in
[the recovery ROM report](stoney-recovery-rom-inventory.md); those payloads do
not establish the missing VFCT metadata or fuse value.

## Source-backed Stoney XCLK

The pinned `vi.c` source returns `10000` in AMDGPU's 10-kHz clock units for
`CHIP_STONEY` when the device is an APU. This represents a 100 MHz XCLK even
though the VBIOS reports 48 MHz. CrOS-Box exposes this as a profile helper only;
it does not use the value to select a fuse revision, create VFCT bytes, execute
SMU firmware, or claim that the unchanged guest initialized AMDGPU.

## Recovery Stoney VBIOS evidence

The recovery bundle's Liara AP image contains three byte-identical copies of
an unchanged 65,024-byte option ROM (SHA-256
`395935110663d4608b84806f3d0adde946a61b6da7bf68efb71b73aeb8d171f3`). Its
PCIR header identifies `1002:98e0`; the public Liara rev6 hardware report
identifies `1002:98e4` at `00:01.0`. Coreboot's published VFCT builder sets the
VFCT record's device ID from the enumerated PCI endpoint independently of the
ROM's PCIR ID. CrOS-Box now supports an explicit `--stoney-vbios ROM` input
together with `--stoney-gpu-probe`: it validates and publishes a generated,
source-shaped VFCT for `00:01.0 / 1002:98e4` and the supplied unmodified ROM.
It does not recover original VFCT bytes, establish that this AP image matches
every Liara revision, or synthesize the unresolved Stoney fuse. The current
guest still stops at the earlier fuse read; no VBIOS handoff or AMDGPU
initialization is claimed. Host-side VFCT and malformed-input tests are
included in the Windows build. Reproduction details are in
[the recovery ROM inventory](stoney-recovery-rom-inventory.md).
