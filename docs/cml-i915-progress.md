# CML i915 integration progress

This document records the opt-in Comet Lake (`8086:9b41`) graphics path and
the boundaries established by original Hatch guest execution.

## Validated contracts

* The CML ACPI PCI resource window is `0x40000000-0xfebfffff`, avoiding the
  1-GiB guest RAM range.
* PCI enumeration now exposes the CML host bridge at `00:00.0` (`8086:9b44`,
  class `060000`), the GPU at `00:02.0` (`8086:9b41`, class `030000`), and a
  CNP-compatible LPC/PCH identity at `00:1f.0` (`8086:a305`, class `060100`).
* The host bridge exposes bounded command and MCHBAR state. It is not a full
  chipset model.
* The GPU exposes the documented firmware-assigned BARs, CML stolen-memory
  profile, GGTT/GMADR translation, and opt-in GVT/PVINFO ABI.
* `FPGA_DBG` (`BAR0+0x42300`) follows the pinned GVT/i915 behavior: reads
  return modeled state and writes clear `FPGA_DBG_RM_NOCLAIM` (bit 31).

The opt-in `--cml-gpu-inferred` profile additionally exposes `SKL_DFSM` as
zero, the documented GVT-style read-only `SFUSE_STRAP` zero, and retained
`PCH_RAWCLK_FREQ` writes. It also models the inferred zero-valued Gen9 fuse,
ring-fault, page-table-error, IPEIR, and EIR status reads/clears, plus
documented `HWSTAM` mask state for the render, video, blitter, and VE rings.
It also applies the pinned GVT `F_MODE_MASK` write semantics to
`GEN6_GT_MODE`: the upper halfword selects writable low bits and the selected
bits are retained. This is an explicitly
inferred software profile, not a claim about Hatch silicon; the default CML
profile still stops at the first unresolved register.

The pinned i915 register header defines `GEN6_TD_FOUR_ROW_DISPATCH_DISABLE` as
bit 5 of this register, and the clock-gating source emits masked writes for
that field. The component test covers that documented bit in addition to the
guest-observed bit-0 write. The bit-0 observation remains guest-trace evidence;
it is not promoted to a CML hardware reset claim.

The same profile also models the separately documented `GEN7_GT_MODE`
register at `BAR0+0x7008` with independent retained state and the same masked
write rule. This does not imply that the guest has reached that register.

The inferred CML profile now also retains the documented Gen6+ GT interrupt
routing state: `GTISR` (`BAR0+0x44010`) derives visible status from pending
`GTIIR` (`0x44018`), enable `GTIER` (`0x4401c`), and mask `GTIMR`
(`0x44014`). `GTIIR` uses write-one-to-clear pending identity. An owner may
submit an observed source through `cml_graphics_mmio_gt_raise`; this latches
pending state. An optional `cml_graphics_mmio_set_gt_irq` callback observes the
derived level transition when pending, enabled, and unmasked state changes. It
is an owner notification only: it does not claim physical APIC routing, reset
values, or guest interrupt delivery. The default profile keeps these accesses
unsupported until the unresolved `SKL_DFSM` identity boundary is crossed. No
reset value or host delivery is fabricated.

The optional GT IRQ owner callback was validated with a pending source that is
initially masked, then enabled, raised, and cleared by GTIIR W1C. It observes
exactly one asserted and one deasserted transition; replacing the callback is
side-effect free. This is still an owner-level state transition, not evidence
of a physical CML interrupt line or original i915 guest delivery.

## Original guest result

The installed, unmodified Hatch kernel reaches i915's GVT/PVINFO detection and
passes the host-bridge lookup. It then reads `FPGA_DBG` successfully. The next
guest access is `SKL_DFSM` at `BAR0+0x51000` and remains an explicit unsupported
MMIO stop. The pinned Hatch header identifies it as a 32-bit `_MMIO(0x51000)`
register and defines display-disable fields at bits 30, 28, 27, 25, 23:22, and
7. The matching `intel_device_info.c` and `intel_cdclk.c` sources consume it
through 32-bit reads to determine disabled display pipes, HDCP/display power,
DSC, and CDCLK limits; no matching guest-path write establishes writable bits
or a state transition. A board/build-matched reset/fuse value is still absent,
so the default profile keeps the stop and does not fabricate one.

With `--cml-gpu-inferred`, the original guest progresses through the above
registers, performs the documented `GEN6_GT_MODE` masked write (`0x10001`),
and then remains in an i915 polling loop for the remainder of the 30-second
run. No unsupported MMIO access, DRM device, or graphical login was observed.
This remains driver-initialization evidence only; the polling dependency is not
yet understood well enough to model.

This is component and guest-integration evidence only. It does not demonstrate
AMDGPU initialization, DRM availability, or a graphical login.

## Tests

* `test-cml-gpu-pci.exe`: CML PCI identity, BARs, host bridge, stolen memory,
  GGTT, GMADR, PVINFO, and FPGA_DBG behavior.
* `scripts/build-windows.ps1`: complete native Windows regression suite passed.
* Original installed Hatch guest: default profile still reaches the documented
  `SKL_DFSM` stop; inferred profile reaches `GEN6_GT_MODE` and then polls
  without producing a DRM device.

## Next dependency

For the default profile, obtain a board/build-matched CML `SKL_DFSM` reset
value, or select a target profile whose fuse state is documented. For the
inferred profile, trace the next i915 state transition after `GEN6_GT_MODE`
without inventing status bits; then implement only established semantics and
rerun the original guest.
