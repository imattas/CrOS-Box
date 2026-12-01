# Eve Kaby Lake GPU profile: PCI identity boundary

CrOS-Box now has an opt-in, evidence-backed PCI identity slice for the original
Eve i915 target. It is deliberately separate from the existing VirtIO display
path and from the Gumboz AMD profile.

## Implemented contract

The profile exposes GPU function `00:02.0` as Intel `8086:591e`, revision `02`,
class `0x030000`, with a 16 MiB non-prefetchable BAR0 at `0xd0000000`.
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
class/revision, and BAR0, then attempts to size BAR2 (PCI configuration offset
`0x18`) for the GGTT aperture. BAR2 sizing is the first unsupported operation:

    KBL GPU PCI write offset=0x18 size=4 value=0xffffffff unsupported

The process exits at that explicit boundary. No i915 MMIO initialization, DRM
node, AMDGPU initialization, or graphical login is claimed.

The regression `vmm/tests/test_eve_kbl_gpu.py` verifies the pinned image/kernel
hashes, the guest-visible identity reads, and the explicit BAR2 stop. It writes
the diagnostic log and metadata under `logs/` during the test; those generated
artifacts are not committed.

## Remaining dependency

The exact Eve BAR2 aperture size/base, reset semantics, and complete PCI resource
contract are not established by the current evidence. Do not copy CML BAR2
defaults or invent a value. The next implementation milestone requires a
published Kaby Lake/Eve resource contract or a matching-board observation, then
focused tests before attaching BAR2 and resuming original i915 initialization.

The Gumboz AMD STRAP0 and ASF01 explicit stops remain unchanged.
