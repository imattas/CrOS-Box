# Eve Intel identity: observed revision and original-driver mapping

A [first-person Pixelbook diagnostic report](https://www.reddit.com/r/chromeos/comments/luzubq/anyone_else_ever_had_vanishing_hardware_wifi/)
includes an i5-7Y57, Chrome 87, Google_Eve.9584.201.0 firmware and a GPU at
00:02.0 with device 591e, revision 02. Its host bridge is 590c, revision 02.
This is published observational evidence, not an authenticated hardware dump.
It supplies neither subsystem IDs nor raw configuration/fuse registers.
Its firmware differs from the preserved AP artifact, and its reported network
hardware failure limits any claim that it represents a fully functioning board.
Do not treat it as proof of every Eve SKU or as a complete emulation profile.

The original Eve kernel revision ca5ac6161115 independently provides the
following source contract:

- INTEL_KBL_ULX_GT2_IDS contains Intel 8086:591e.
- The enclosing GT2 table selects kbl_gt2_info: Kaby Lake, Gen9, GT2.
- Subsystem IDs are wildcards. The PCI class mask checks the display base
  class, not just VGA.
- PCI revision 2 indexes kbl_revids to **GT C0 and display B0**. It is not
  a single stepping ordinal. Treating numeric 2 as KBL_REVID_B1 would be wrong.

References at the exact original kernel revision:

- [PCI ID macros](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/include/drm/i915_pciids.h)
- [Platform table](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/i915/i915_pci.c)
- [Separate GT/display revision table](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/i915/gt/intel_workarounds.c)

## Reproduction

    .venv-tools/Scripts/python.exe tools/audit_eve_gpu_identity.py

The tool checks hashes of all seven downloaded source files before use. It
compiles the original PCI header, stepping enum, structure and revision table
in a temporary host harness. All 262,144 device/vendor/class comparisons pass,
as do subsystem-wildcard checks and the original revision-2 mapping check.
This executes table data, not Linux PCI enumeration or i915 initialization.
Platform mapping is checked statically. Results and hashes are retained in
[the evidence manifest](eve-gpu-identity-evidence.json).

The matching kernel has no intel_step.c at the attempted path. Its revision
contract resides in intel_workarounds.c and i915_drv.h. Hatch's newer stepping
implementation must not be used as evidence for this original Eve kernel.

## Remaining identity and initialization dependencies

[Original topology initialization](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/i915/gt/intel_sseu.c)
reads GEN8_FUSE2 at MMIO offset 0x9120. Slice-enable bits are 27:25 and
subslice-disable bits are 23:20. For each enabled slice it reads
GEN9_EU_DISABLE at 0x9134 + 4 * slice and derives enabled execution units
from each subslice's disable byte. GT2 alone does not establish these full
register values, nor is an advertised total EU count sufficient to recover
their exact distribution or reserved fields.

[Original runtime display discovery](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/i915/intel_device_info.c)
also reads SKL_DFSM at 0x51000. Pipe-disable bits 30, 21 and 28 affect A/B/C;
other bits affect HDCP and display power functionality. A working physical
panel does not establish a full raw DFSM value. None of these registers has
been assigned a speculative response.

Current cml_graphics_mmio and cml_igd_memory components are configured
Comet Lake adapters. Their tested BAR/GGTT and stolen-memory behavior cannot
be relabeled Kaby Lake without checking the corresponding platform contract.
KBL power, timing and plane components remain host-owned standalone models.
The [original VBT](eve-vbt-provenance.md) and
[panel configuration](eve-display-table.md) are available, but they do not
resolve these topology or memory dependencies.

## Integration decision

Do not attach an apparently complete Intel GPU merely because the PCI table
matches. This audit narrows the revision question and identifies the exact
remaining topology inputs; it does not establish a bootable GPU profile.
No VM device or guest artifact changed. No new guest boot, full Windows
regression run, DRM node or graphical login is claimed. Gumboz's STRAP0 and
ASF01 explicit stops remain unchanged.

Next audit the Kaby Lake host-bridge/graphics memory contract against the
existing CML adapter, while retaining the unresolved fuse values explicitly.
That comparison can establish which existing components are reusable without
fabricating physical silicon state.

## Opt-in inferred Eve topology

Public Pixelbook Eve reports identify the device as Kaby Lake-Y GT2 with 24
execution units and a working i915 display stack, but do not publish raw fuse
registers. CrOS-Box therefore has an explicit `--kbl-gpu-eve-inferred` profile
for advancing driver discovery without presenting an inference as a hardware
dump. It exposes `GEN8_FUSE2` as one enabled slice with no disabled subslices,
three zero `GEN9_EU_DISABLE` registers, and zero `SKL_DFSM`. These values are a
testable GT2/24-EU inference only; the default profile still stops at each
unresolved register.

The profile then implements the documented i915 `HWSTAM` register at BAR0
offset `0x2098`. The register resets to `0xffffffff` (all hardware-status-page
interrupt bits masked), accepts aligned 32-bit writes, and returns the retained
mask on reads. Unsupported widths remain explicit failures. This is mask state
only; no interrupt is generated or acknowledged by a register access.

Evidence: the pinned Eve i915 header names `HWSTAM` at `0x2098`; ChromiumOS
i915 IRQ setup programs the register; and Intel's PRM documents the default and
mask semantics ([header](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/chromeos-3.8/drivers/gpu/drm/i915/i915_reg.h),
[i915 IRQ setup](https://android.googlesource.com/kernel/common/+/77a829804e5c5723bcc86a50febd4179aea39c98/drivers/gpu/drm/i915/i915_irq.c),
[Intel PRM](https://cdrdv2-public.intel.com/690873/intel-gfx-prm-osrc-hsw-commandreference-registers_0.pdf#page=38)).

The inferred guest trace then reaches `GEN8_RING_FAULT_REG` at BAR0+`0x4094`.
The pinned header defines per-engine status registers at `0x4094 + 0x100*n`.
CrOS-Box exposes their reset-cleared status as read-only; writes and
misaligned offsets remain explicit failures. No fault, engine ID, or
acknowledgement is synthesized.

The same trace now reads reset-cleared `PGTBL_ER` (`0x2024`), `IPEIR_I965`
(`0x2064`), `EIR`/`EMR`/`ESR` (`0x20b0`/`0x20b4`/`0x20b8`), and the global
`GEN6_GT_MODE` register (`0x20d0`). The `0x20d0` access is classified as
`GT_MODE` on this Gen9 path, so its aligned DWORD value is retained across
reads and writes. Non-overlapping ring DMA fault-address registers remain
reset-cleared read-only status. The next guest dependency is the MMIO operation
after `GT_MODE`; no fault address or completion is fabricated.

The error-interrupt subset now follows the pinned ChromiumOS i915 lifecycle:
`EIR` is reset-cleared status with write-one-to-clear behavior, and `EMR` is a
retained writable error mask. `ESR` remains reset-cleared read-only status because
this profile has no established guest-clear transition for it. These operations
only change the modeled register state; they do not synthesize an error source or
deliver an interrupt.

The adjacent classic i915 interrupt triplet is modeled as well: `IER` (`0x20a0`)
retains enable bits, `IIR` (`0x20a4`) clears pending identity bits on writes of
ones, and `ISR` (`0x20ac`) is read-only status. The addresses and write patterns
come from the pinned ChromiumOS `i915_reg.h` and `i915_irq.c`; no pending source
is fabricated, and no host interrupt is delivered by these register accesses.

The Gen6+ GT routing triplet is now represented similarly: `GTIMR` (`0x44014`)
retains the mask, `GTIIR` (`0x44018`) uses write-one-to-clear pending identity,
and `GTIER` (`0x4401c`) retains enable bits. These registers provide policy and
acknowledgement state only; ring activity does not implicitly raise a GT event.

The KBL owner also supports an explicit `kbl_gpu_pci_gt_raise` input for an
owner-observed GT source. Its pending state is exposed through `GTIIR` W1C and
the optional owner callback follows `GTIIR & GTIER & ~GTIMR`, so masking,
enabling, and acknowledgement produce real level transitions. No source is
generated by MMIO access, and this callback does not claim physical APIC
routing or GPU command completion.

The KBL PCI owner now also has an integration-level clocked-display test. After
the documented power, plane, pipe, and timing prerequisites are established, a
real timeline edge updates `PIPEASTAT` bit 1 and `DEISR` bit 0; `DEIIR` is
published only when `DEIER` permits the event and `DEIMR` does not mask it.
The test acknowledges `DEIIR` and verifies the state through the PCI MMIO
handler. This is a component/owner contract test, not evidence that the
unmodified Eve guest has reached modesetting.

The documented Gen6 power-management interrupt block is modeled with the same
bounded semantics: `PMISR` (`0x44020`) is read-only source status, `PMIMR`
(`0x44024`) and `PMIER` (`0x4402c`) retain masks/enables, and `PMIIR` (`0x44028`)
acknowledges pending bits written as ones. No RPS, thermal, or mailbox event is
created by a register access.

The display-engine interrupt block is now represented as well: `DEISR`
(`0x44000`) is read-only source status, `DEIMR` (`0x44004`) and `DEIER`
(`0x4400c`) retain mask/enable policy, and `DEIIR` (`0x44008`) acknowledges
pending identity bits written as ones. This supplies display interrupt register
state without fabricating vblank, flip completion, or scanout activity.

The explicit display-clock API now connects the existing progressive timing
timeline to that state: when configured timing advances across a vblank boundary,
`DEISR` latches the documented pipe-A vblank source bit and `DEIIR` latches it
only when `DEIER` enables and `DEIMR` unmasks it. Unconfigured, stopped, or
clock-lost displays produce no event. This remains a host-driven component
contract; it does not claim a physical panel or graphical login.

The KBL PCI owner also exposes an optional `kbl_gpu_pci_set_vblank_irq` owner
callback. It reports level transitions derived from pending `DEIIR`, `DEIER`,
and `DEIMR`: a configured, enabled, unmasked pipe-A vblank asserts the level,
and W1C acknowledgement or masking deasserts it. Masked or unconfigured timing
does not assert. This is an owner synchronization level, not fabricated
guest/APIC delivery or evidence of original-driver modesetting.

Pipe-A `PIPESTAT` at `BAR0+0x70024` is also modeled for the documented vblank
status/enable path. Its low status bits clear on writes of ones, while the
upper-half enable bits are retained. A modeled vblank sets
`PIPE_VBLANK_INTERRUPT_STATUS` only when `PIPE_VBLANK_INTERRUPT_ENABLE` is
enabled; no other pipe, hotplug, CRC, or flip source is synthesized.

With the explicit inferred-Eve profile, the unmodified guest now consumes the
documented topology state, programs these status/GT-mode controls, and reaches
the modeled graphics-reset loop without an unknown MMIO access. This is a
guest-integration boundary only; it does not demonstrate command execution,
DRM registration, scanout, or graphical login.

The KBL model also exposes the separately defined `GEN7_GT_MODE` register at
BAR0+`0x7008` with independent retained state and the same i915 masked-write
encoding. Component tests cover reset state, a masked bit update, invalid
width/address rejection, and clearing through `GEN6_GDRST`. This extends the
documented Intel register surface without inferring a Kaby Lake fuse value; the
original guest has not yet reached this register.

The KBL PCI owner now exposes the established active-plane pixel path through
`kbl_gpu_pci_display_frame_info()` and
`kbl_gpu_pci_display_fetch_line()`. These APIs only operate after the existing
power-well, plane-latch, pipe, and clock prerequisites are satisfied; they use
the configured GGTT and guest-memory policy and return real source bytes. The
PCI regression maps a surface, fetches a complete row, verifies the bytes, and
rejects an out-of-range row. This is component/owner display evidence, not
proof that the unmodified Eve driver has reached modesetting or graphical
login.

The adjacent GVT/i915 `F_MODE_MASK` controls `CACHE_MODE_0_GEN7` (`0x7000`),
`CACHE_MODE_1` (`0x7004`) and legacy `CACHE_MODE_0` (`0x2120`) are modeled as
independent retained DWORD state with the same mask-enable encoding. Their
values are not applied to memory timing or cache policy, and reset clears them;
unsupported widths and offsets still fail explicitly.

The same source-backed contract now covers `_3D_CHICKEN3` (`0x2090`),
`GEN7_COMMON_SLICE_CHICKEN1` (`0x7010`) and `COMMON_SLICE_CHICKEN2` (`0x7014`)
as independent masked DWORD state. These are register-level workaround controls
only: no rendering, cache, or execution-unit behavior is inferred from their
bits, and graphics reset clears them.

The pinned GVT handler table also classifies `FF_SLICE_CS_CHICKEN2` (`0x20e4`)
and the address-defined controls at `0x20dc` and `0x2470` as `F_MODE_MASK`
registers. CrOS-Box retains each register independently, applies the documented
masked-write encoding, rejects unsupported widths/offsets, and clears the state
on graphics reset. This adds no guessed GPU identity, rendering, cache, or
workaround effect.

The pinned Eve i915 register header defines `GFX_MODE` (`0x2520`) and
`GFX_MODE_GEN7` (`0x229c`) with masked control bits including explicit TLB
invalidation, replay mode, surface-fault enable, PPGTT enable, and run-list
enable. CrOS-Box retains the selected masked bits and clears them on graphics
reset. The model deliberately does not claim that these writes execute a TLB
flush, start GuC DMA, render, or complete any other GPU operation.

The KBL virtual-GVT profile initializes the three documented Gen9 forcewake
domains as ready. This follows the pinned GVT `mul_force_wake_write` handler,
which mirrors each masked request into its paired acknowledgement register
immediately (`0xd84`, `0x130044`, or `0xd88`). Component tests cover request
masking and acknowledgement readback. This is virtual-GPU acknowledgement
behavior, not a claim about physical power-well timing.

The original unmodified Eve kernel now exercises this contract: its forcewake
poll observes the published acknowledgement and advances to the next explicit
boundary, `GEN6_FUSE2` at BAR0+`0x9120`. The integration regression records that
stop; it does not treat the fuse value as known or fabricate a topology result.

The pinned GVT table also classifies `GAM_ECOCHK` (`0x4090`) as command
accessible. The KBL model now retains aligned DWORD reads/writes and clears the
register on graphics reset. Its documented workaround bits are not applied to
cache, TLB, or execution behavior.

The same table exposes `GEN8_CS_CHICKEN1` (`0x2580`) as an `F_MODE_MASK`
control. The model applies the documented masked DWORD state transition and
clears it on graphics reset; preemption and command-execution effects remain
outside the implemented contract.

The RCS ring handler also classifies `GEN9_CSFE_CHICKEN1_RCS` at
`0x2000 + 0xd4` (`0x20d4`) as `F_MODE_MASK`; its documented bit 2 is retained
with the same masked DWORD semantics and reset clearing. No preemption or
context-switch side effect is synthesized.

`GEN8_HDC_CHICKEN1` (`0x7304`) is likewise registered by the pinned GVT table
as an `F_MODE_MASK` control. CrOS-Box now retains its masked DWORD state and
clears it on graphics reset; HDC coherency and cache effects are not inferred.

`GEN9_WM_CHICKEN3` (`0x5588`) is also registered as `F_MODE_MASK`, with the
documented `GEN9_FACTOR_IN_CLR_VAL_HIZ` bit. The model retains masked DWORD
state and clears it on reset without synthesizing HiZ or rendering behavior.

The paired `HDC_CHICKEN0` register (`0x7300`) is likewise a pinned GVT
`F_MODE_MASK` control. Its masked DWORD state is retained and reset-cleared;
the documented non-coherency and fetch-control bits are not applied to memory
behavior by this component-level model.

The pinned GVT table also exposes `GEN7_SQ_CHICKEN_MBCUNIT_CONFIG` (`0x9030`)
as command-accessible, with `GEN7_SQ_CHICKEN_MBCUNIT_SQINTMOB` at bit 11 in the
Eve header. CrOS-Box retains aligned DWORD state and clears it on reset without
claiming sampler or cache behavior.

The pinned GVT table also registers `GEN8_ROW_CHICKEN` (`0xe4f0`) as an
`F_MODE_MASK` control. Its masked DWORD state is retained and reset-cleared;
row/3D workaround effects are intentionally outside this model.

Its paired `GEN7_ROW_CHICKEN2` (`0xe4f4`) is also an `F_MODE_MASK` control in
the pinned GVT table. The model retains masked DWORD state and clears it on
reset without applying clock-gating or push-constant behavior.

The pinned GVT table exposes `GEN8_UCGCTL6` (`0x9430`) as command-accessible;
its documented clock-gating bits are retained as DWORD state and reset-cleared,
without changing modeled clock behavior.

The pinned GVT ring table exposes `RING_TAIL`, `RING_HEAD`, `RING_START`, and
`RING_CTL` at the RCS (`0x2000`), BSD (`0x4000` and `0x12000`), VEBOX
(`0x1a000`), and BLT (`0x22000`) bases. The model now retains aligned DWORD
state for these registers and clears it on graphics reset. It deliberately does
not fetch, parse, execute, or complete ring commands.

The corresponding `RING_ACTHD` and `RING_ACTHD_UDW` status reads are exposed as
reset-cleared idle values for each supported ring; writes are rejected. No
active-head movement is claimed because the model does not execute batches.

The per-ring `RING_MODE` register at `base + 0x29c` is also retained with the
documented masked-write encoding and reset clearing. This models mode state
only; run-list, interrupt-steering, and fault-enable effects are not executed.

The pinned GVT ring table also exposes per-ring `RING_IMR` at `base + 0xa8`.
CrOS-Box retains this as independent DWORD state for each supported engine and
clears it on graphics reset. The existing `RING_HWSTAM` offsets are handled by
the shared hardware-status-mask contract rather than duplicated as ring-local
state. These registers do not synthesize interrupt delivery or imply GPU
command completion; actual interrupt routing remains a separate modeled
contract.

Follow-up: [Eve memory discovery tests](eve-graphics-memory.md) now exercise
the original functions against the six existing configured layouts and confirm
the KBL GGTT alias geometry. Flush ordering and complete PCI/reset semantics
remain unresolved; no CML adapter has been relabeled or attached to Eve.
The inferred trace also exercises Gen8 per-engine reset control. At BAR0
offsets `0x220d0` (BLT), `0x120d0` (BSD), and `0x1a0d0` (VEBOX), CrOS-Box
implements i915 masked writes (`0x10001` request-reset and `0x10000` clear)
with independent request state. Reads report `READY_TO_RESET` while the
modeled engine is idle. No GPU work or reset completion is implied beyond that
documented idle-state contract.

The following source-backed initialization state is also modeled: reset-cleared
`CTC_MODE` (`0xa26c`) for Gen9 timestamp-source selection, reset-cleared
`HSW_EDRAM_CAP` (`0x120010`) with no inferred eDRAM, and paired
`GEN8_PRIVATE_PAT_LO/HI` (`0x40e0/0x40e4`) stateful DWORD registers. The guest
writes the private PAT values `0x000a0907` and `0x3b2b1b0b`; subsequent reads
retain those exact values. PAT state is register state only and is not silently
applied to GGTT translation.

`GEN6_GDRST` (`0x941c`) now accepts documented graphics-domain reset requests,
completes them for the idle modeled device, clears dynamic engine/status state,
and returns zero on the following read. PCI identity, inferred topology, and
immutable firmware-facing data survive reset.

The latest original-guest run completed these accesses without a new
unsupported-MMIO stop, then hit repeated port-`0x64`/`0xfe` platform resets
until the diagnostic time limit. The same reset behavior occurs with the
baseline VirtIO probe using this read-only recovery image, so it is not
attributed to i915 alone. No `/dev/dri` node, successful DRM initialization,
or graphical login was observed; this remains a driver-progression experiment
rather than a complete GPU.

The loop investigation found and corrected a modeling error: i915 masked writes
such as `0x10001` and `0x10000` are commands, not stored register values. The
model now applies the selected high-half mask to the low-half state, and guest
reads return `1`/`0` as hardware state. The remaining repeated reset/workaround
cycle therefore reflects an unresolved later i915 dependency, not an invalid
masked-write echo.

### Reset-loop classification

The inferred guest trace writes `0x1` to the modeled `GEN6_GDRST` register,
observes the documented idle completion (`0` on readback), then writes PAT state
and issues byte `0xfe` to I/O port `0x64`. In the PS/2 controller contract,
`0xfe` is the keyboard-controller system-reset request; it is not a GPU MMIO
completion and should not be swallowed by the GPU model. CrOS-Box records the
request and recreates the virtual hardware, preserving the direct-kernel
diagnostic path. The same port-`0x64`/`0xfe` behavior appears in the baseline
VirtIO probe, so this evidence does not identify the reset as a KBL-specific
driver failure. Repeated resets are therefore classified as a real guest
platform reboot request after an unresolved later i915 transition, not as a
missing GPU reset acknowledgement. The reset behavior remains enabled and is
not converted into a successful return.
