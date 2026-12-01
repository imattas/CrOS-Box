# Comet Lake GPU PCI component

`cml_gpu_pci` packages the independently tested Comet Lake graphics adapters
behind one PCI-function-shaped owner. It is the next Intel GPU capability after
the standalone BAR/GGTT, fence, forcewake, GMADR and stolen-memory models.

## Supported contract

The profile exposes the source-backed CML-U GT2 display identity `8086:9b41`,
revision `02`, class `030000`, a 16 MiB graphics BAR at `0xd0000000`, and a
256 MiB prefetchable GMADR at `0xc0000000` after normal PCI BAR programming.
The matching ID and revision are checked by `tools/audit_hatch_gpu_identity.py`;
the BAR/GGTT behavior is documented in
[comet-lake-gtt-bus.md](comet-lake-gtt-bus.md) and
[comet-lake-gmadr.md](comet-lake-gmadr.md).

The default configured memory snapshot is the already-supported 64 MiB DSM /
8 MiB GSM layout from `cml_igd_memory` (`GGC=0x2c0`, `BDSM=0x3c000000`,
`BGSM=0x3b800000`, `TOLUD=0x40000000`). This is an explicit component input,
not a claim about every Helios board's reset state.

BAR0 routes only documented CML graphics MMIO: Gen9 GGTT, fence registers,
forcewake, and the exact GGTT invalidation write. GMADR transfers use the
existing fence translator, GGTT window, guest-memory bounds, and caller-supplied
DMA policy. Unknown registers, unsupported widths, disabled memory, missing
readiness, invalid PTEs, and failed DMA policy remain failures; no completion or
hardware value is fabricated.

## Validation and scope

`test_cml_gpu_pci.c` checks PCI identity, command/BAR programming, stolen-memory
readback, the documented flush request, GGTT-backed GMADR writes, invalid MMIO,
and rejected configuration accesses. The test is part of the native Windows
regression script.

The adapter is now attached to WHP behind the opt-in `--cml-gpu-probe` profile.
An original Hatch guest run discovered and sized the PCI function, but did not
assign or enable its BARs. Consequently the run did not exercise i915 MMIO,
DRM-node creation, rendering, scanout, or graphical login. Completing guest
integration still requires an explicit profile for Hatch's host
bridge/resource windows, ACPI/VBT, stolen-memory reservations, and
guest-visible interrupt/reset behavior; none of those contracts is fabricated
here.

For diagnostic firmware-style assignment, `--cml-gpu-preassigned` starts from
the same component but assigns the tested virtual BAR bases before guest boot.
This is deliberately separate from the default profile and does not represent
physical CML reset state. With the unchanged Hatch guest it reaches the first
BAR0 MMIO access at offset `0x78000` and stops explicitly because that 8-byte
register contract is not yet documented in this profile. No i915/DRM or
graphical-login result is claimed.

The separate `--cml-gpu-pvinfo` profile enables only the pinned Intel GVT
PVINFO software contract at BAR0+`0x78000` after assigning those same virtual
BARs. This lets the unchanged Hatch guest consume the documented PVINFO header
without treating it as physical CML hardware. The guest currently reaches the
bounded time limit after reading the header; DRM and graphical login remain
unproven.

The PCI configuration model also returns the class-code bytes consistently for
sub-width reads (`0x0a` now returns `0x0300`), matching the full class value at
offset `0x08`. The unchanged Hatch trace exercised this path and continued to
the same explicit PVINFO/time-limit boundary.
