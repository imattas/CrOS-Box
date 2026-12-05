# Eve Kaby Lake GPU profile: PCI identity boundary

CrOS-Box now has an opt-in, evidence-backed PCI identity slice for the original
Eve i915 target. It is deliberately separate from the existing VirtIO display
path and from the Gumboz AMD profile.

## Implemented contract

The profile exposes GPU function `00:02.0` as Intel `8086:591e`, revision `02`,
class `0x030000`, with a 16 MiB non-prefetchable BAR0 at `0xd0000000` and a
256 MiB prefetchable GMADR BAR2 at `0xc0000000`. Intel's published guidance
identifies 256 MiB as the default integrated-graphics aperture for processors
of this generation; the guest may probe and relocate the BAR normally.
The identity and revision are supported by the pinned Eve i915 PCI tables and
the documented revision-2 mapping in [the identity audit](eve-gpu-identity.md).
The BAR0 layout and 8 MiB GGTT alias are supported by the Kaby Lake memory-views
PRM evidence recorded in [the memory audit](eve-graphics-memory.md).
The guest-visible GGC word at PCI config offset `0x50` is not configured by
this profile: the original KBL driver decodes GGMS from bits 7:6 and the exact
Eve firmware-programmed GMS/GGMS/lock state is not established. Consequently
the guest read is an explicit stop; the internal 8 MiB component window is not
used as evidence for a guest-visible register value.

The native profile also exposes the matching Eve host bridge at `00:00.0` as
Intel `8086:590c`, revision `02`, class `0x060000`. Its standard PCI header,
command register, absent BAR/window fields, and interrupt fields are modeled.
The MCHBAR field at config `0x48–0x4f` is a stateful 64-bit register with reset
zero, writable base bits `38:15`, enable bit `0`, and reserved bits masked out.
It does not assign a base address or synthesize MCHBAR contents. These semantics
come from the pinned Intel processor register reference and the original i915
`intel_setup_mchbar()` path; identity and revision come from the [Eve identity
evidence](eve-gpu-identity.md).

The profile now also has a standalone, source-scoped Gen8/9 PPGTT translator.
It walks Eve's pinned full-PPGTT shape (PML4, PDPT, PD, PT) using 4 KiB entries,
enforces the Kaby Lake 39-bit DMA mask, and performs no writes or implicit page
allocation. Missing entries, malformed addresses, huge-page entries and
out-of-range virtual addresses remain explicit failures. This component is
ready to be connected to `g2v_notify` only after the VM supplies guest-memory
ownership and shadow-page-table lifecycle state.

The model accepts PCI command-memory enable, BAR0 sizing/restoration, and
documented GGTT-window accesses through the existing bounded Gen9 window. It
records the documented GGTT invalidation request at BAR0 offset `0x101008` only
when the guest writes the aligned DWORD value `1`; unsupported widths, values,
and accesses remain explicit failures.

The Intel-published GVT contract at BAR0 offset `0x78000` exposes the PVINFO
header and resource fields. Its magic (`0x4776544776544776`), version 1.0,
vGPU id, capability bits, mappable GMADR allocation, and fence count come from
the unchanged `i915_pvinfo.h`/`populate_pvinfo_page()` definitions. The
documented `display_ready` DWORD at offset `0x787e4` is also modeled: a valid
DWORD write records the source-defined boolean display-owner state (zero or
nonzero). The source handler's host uevent has no equivalent Windows presenter
side effect yet. The passive PDP root DWORDs (`0x78818` through `0x78837`) and
execlist context descriptor DWORDs (`0x78838` and `0x7883c`) are retained as
guest-to-host state exactly as the source handler does before notification.
`g2v_notify` at `0x787f8` now consumes the documented
full-PPGTT L4 create/destroy and execlist context create/destroy notifications
when guest RAM is bound and lifecycle ordering is valid. L3 notifications,
unknown notifications, and requests without an in-range PDP root remain
explicit failures. This is lifecycle validation only; it does not yet shadow
page tables or submit GPU work. The allocation
describes this profile's 256 MiB GMADR; it is not evidence of a physical Eve
resource map.

The 256 MiB GMADR is backed by a sparse, bounds-checked linear aperture for
CPU-visible component testing. Reads from untouched pages return zero; writes
persist within the aperture, including accesses crossing a 4 KiB page boundary.
Accesses require PCI memory decoding, reject unsupported widths and out-of-range
addresses, and do not allocate or translate hidden GPU resources. This is an
aperture and memory-safety capability only; it is not evidence of Eve's surface
tiling, fence, GGTT, or submission semantics.

The PCI BAR0 path also exposes the separately validated Kaby Lake display-domain
subset: `PWR_WELL_CTL1/2` and the documented plane-1/A control, stride, size,
surface, offset, and live-surface registers. Power requests remain pending until
an owner reports real fuse/power completion; no completion, clock lock, vblank,
or scanout is synthesized. Plane state is therefore gated by the same documented
power ownership and lifecycle rules as the standalone component.

Gen9 FENCE_0 through FENCE_31 are also connected at BAR0 `0x100000–0x1000ff`.
The existing documented fence model validates reserved bits, bounds, pitch,
overlap, and quiescent updates. GMADR byte accesses now pass through its X/Y
translation before sparse backing is touched, so tiled reads and writes have
observable translated memory effects rather than a linear alias. Invalid fence
state and translations fail atomically; no GPU command completion is implied.

BAR0 `0x6c05c` also exposes the separately validated DPLL-to-DDI routing
programming register. Manual override, PLL selection, and clock-off state are
stored and read back with reserved-bit and quiescence checks. Automatic routing
changes remain unsupported, and the register never reports PLL lock, CDCLK
readiness, pixel-clock generation, or DisplayPort link training.

The native and synthetic PCI profiles also route the source-backed Gen9
forcewake handshake: render `0xa278`/`0x0d84`, GT `0xa188`/`0x130044`, and
media `0xa270`/`0x0d88`. Masked request writes and acknowledgement reads retain
the component's owner-driven readiness rules. No domain is marked ready by a
guest write, and no power transition or GPU work completion is synthesized.

## Current original-guest result

The current unchanged Eve probe establishes only the source-backed PCI
identity/class reads before stopping at the unverified GGC word at config
offset `0x50`. An earlier model reported `0x0300` as an 8 MiB GGTT, but the
pinned driver decodes GGMS from bits 7:6; `0x0300` actually encodes GGMS=0 and
GMS=3. That invalid state contaminated all downstream KBL guest traces. See
the correction in [the reset lifecycle evidence](eve-reset-lifecycle.md).
There is no current evidence of Eve i915 MMIO initialization, DRM, or desktop
availability until a matching GGC value is established.

## Historical original-guest result (invalidated by GGC correction)

The exact, unmodified Eve kernel and recovery image were run with
`--kbl-gpu-probe`. The original PCI probe reads the implemented vendor/device,
class/revision, sizes/restores BAR0 and BAR2, probes the absent BAR4 at
configuration offset `0x20`, and then continues into i915 initialization.
The absent BAR4 probe is handled using the PCI rule that an unimplemented BAR
reads as zero and ignores sizing writes.

The absent BAR4 and expansion-ROM probes are handled as unimplemented PCI
resources. The guest then reads the documented PVINFO header at BAR0 offset
`0x78000`. This is a real guest-visible virtualization transition, but i915
immediately resets repeatedly because the scheduler, resource ballooning,
submission, and display-owner contract are absent. No fabricated completion is
returned; the diagnostic ends at the reset/time-limit boundary.

The process reaches the PVINFO contract and then exits at the reset/time-limit
boundary. No DRM node, i915 rendering, or graphical login is claimed.

The regression `tests/test_eve_kbl_gpu.py` verifies the pinned image/kernel
hashes, the guest-visible identity/PVINFO reads, and the reset boundary. It writes
the diagnostic log and metadata under `logs/` during the test; those generated
artifacts are not committed.

## Native-profile probe

The VMM also provides `--kbl-gpu-native`. This keeps the documented Eve PCI
identity, BAR sizing, GMADR, display, fence, and DPLL components, while disabling
the synthetic GVT/PVINFO window. The separation prevents a virtualization-only
contract from being mistaken for native hardware behavior. Intel's published
MMIO PRM states that `0x78000–0x78fff` is reserved for software virtualization:
real hardware returns zero for reads and ignores writes
([Volume 13, SW Virtualization Reserved MMIO range](https://kiwitree.net/~lina/intel-gfx-docs/prm/bdw/intel-gfx-prm-osrc-bdw-vol13-mmio_1.pdf#page=8)).
The native profile implements exactly those read/write semantics, while the
synthetic profile retains its separate PVINFO contract.

The source-backed `FPGA_DBG` register at BAR0+`0x42300` is modeled for Kaby
Lake. Reads expose the unclaimed-MMIO bit state; writes clear bit 31 as the
pinned i915 uncore path does after checking it. This is stateful register
behavior only and does not imply that other GT or MCHBAR registers exist.

Running the unchanged Eve kernel (`5.4.275-22664-gca5ac6161115`, SHA-256
`5b6ac80c65af6ecc39c6122bfa8eedccd79e631d4aad528f71cde57e56f9314b`) in this
mode reached PCI discovery of `00:00.0` (`8086:590c`) and `00:02.0`
(`8086:591e`, revision `02`), BAR sizing and assignment for the 16 MiB MMIO
and 256 MiB GMADR apertures, i915 device enablement, the reserved-MMIO zero
read, forcewake clearing writes, the `FPGA_DBG` read at GPA `0xd0042300`, and
the stateful MCHBAR read. The synthetic profile then stops explicitly at
`GEN8_FUSE2`, GPA `0xd0009120`; the Eve audit identifies its slice/subslice fuse
bits as unresolved. The native profile reaches the GT forcewake acknowledgement
poll at GPA `0xd0130044` and remains in the documented owner-driven wait until
the diagnostic time limit. Neither result demonstrates DRM initialization, a
usable `/dev/dri`, or graphical login.

## Remaining dependency

Eve-specific fuse values, reset behavior, and the complete GMADR surface/fence
translation contract are not established. GPU topology, surface operations,
tiling, fences, and submission therefore remain explicit failures; do not copy
CML surface semantics or invent completion. The next implementation milestone
requires a published Kaby Lake/Eve fuse/topology or resource contract before
resuming original i915 initialization.

The Gumboz AMD STRAP0 and ASF01 explicit stops remain unchanged.

## Inferred-topology diagnostic path

`--kbl-gpu-eve-inferred` selects the separately labeled public-evidence
inference described in `eve-gpu-identity.md`. It is not enabled by default and
does not change the stock guest. In a run with the original Eve kernel it
advanced past the unresolved topology reads (`0x9120`, `0x9134`) and reached
the next i915 operation, a write of `0xffffffff` to BAR0+`0x2098` (`HWSTAM`).
That write is now modeled as documented mask state. The same run remains
blocked at later unsupported i915 MMIO, so no DRM node or graphical login is
claimed.
