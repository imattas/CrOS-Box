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

The model accepts PCI command-memory enable, BAR0 sizing/restoration, and
documented GGTT-window accesses through the existing bounded Gen9 window. It
records the documented GGTT invalidation request at BAR0 offset `0x101008` only
when the guest writes the aligned DWORD value `1`; unsupported widths, values,
and accesses remain explicit failures.

## Original-guest result

The exact, unmodified Eve kernel and recovery image were run with
`--kbl-gpu-probe`. The original PCI probe reads the implemented vendor/device,
class/revision, sizes/restores BAR0 and BAR2, probes the absent BAR4 at
configuration offset `0x20`, and then continues into i915 initialization.
The absent BAR4 probe is handled using the PCI rule that an unimplemented BAR
reads as zero and ignores sizing writes.

The absent BAR4 and expansion-ROM probes are handled as unimplemented PCI
resources. The guest then reaches a read at BAR0 offset `0x78000`. Intel's
published Gen9 MMIO PRM reserves `0x78000`–`0x78fff` for VMM communication and
states that no real hardware register may occupy that range. The communication
protocol is not established for this profile, so the read remains an explicit
unsupported MMIO stop.

The process exits at that explicit boundary. No i915 MMIO initialization, DRM
node, AMDGPU initialization, or graphical login is claimed.

The regression `vmm/tests/test_eve_kbl_gpu.py` verifies the pinned image/kernel
hashes, the guest-visible identity reads, and the explicit unsupported boundary. It writes
the diagnostic log and metadata under `logs/` during the test; those generated
artifacts are not committed.

## Remaining dependency

The default aperture size is documented, but Eve-specific reset behavior and
the complete GMADR surface/fence translation contract are not established. BAR2
surface accesses therefore remain explicit failures; do not copy CML surface
semantics or invent completion. The next implementation milestone requires a
published Kaby Lake/Eve resource or fence contract, then focused tests before
servicing GMADR accesses and resuming original i915 initialization.

The Gumboz AMD STRAP0 and ASF01 explicit stops remain unchanged.
