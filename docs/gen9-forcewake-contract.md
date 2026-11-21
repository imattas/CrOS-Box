# Gen9 forcewake: next uncore integration contract

This investigation traces original Hatch kernel `a4b7ca125cbd`, rather than
assuming that the implemented GGTT window is the driver's first hardware
dependency. It establishes a candidate implementation contract; no forcewake
device has been implemented or attached by this change.

Subsequent work adds an [internal handshake component](gen9-forcewake-component.md).
It does not supply the missing platform power/reset contract or guest attachment.

## Probe ordering

In `i915_driver_probe`, PCI enable and early software initialization precede
vGPU detection, GT probing, and `i915_driver_mmio_probe`. The latter first
requires a host bridge at bus 0, device/function 0 in the GPU's PCI domain.
It then initializes each uncore, configures MCHBAR, discovers runtime device
information, initializes GT MMIO, and sanitizes GPU state. This is source
control flow, not an observed guest transaction trace; called functions can
perform additional accesses before and between these steps.

For non-vGPU Gen9, `intel_uncore_init_mmio` enables forcewake support.
`intel_uncore_fw_domains_init` creates the following three domains:

| Domain | Request register | Acknowledgement register |
| --- | --- | --- |
| Render | `0xa278` | `0x0d84` |
| GT | `0xa188` | `0x130044` |
| Media | `0xa270` | `0x0d88` |

Each `fw_domain_init` calls `fw_domain_reset`. Gen9's reset operation writes
`0xffff0000` through the masked clear helper. This is a software request to
clear all request bits, not evidence that every reset cause has identical
hardware semantics. `forcewake_early_sanitize` subsequently resets forcewake
again. Ordinary acquisition waits for bit 0 to clear, writes a masked set,
then waits for acknowledgement bit 0. Release uses a masked clear. The Gen9
fallback uses bit 15 and repeated polling with a delay; an emulator must not
convert timeout paths into success.

## Published evidence and limits

[Intel's Skylake MMIO manual, PDF page 4](https://cdrdv2-public.intel.com/685894/intel-gfx-prm-osrc-skl-vol13-mmio.pdf)
requires software to request wake and poll the matching acknowledgement before
accessing a potentially powered-down domain. Its render/media pairs match
the pinned driver's Gen9 paths. The GT row includes an editorial question
about moving the acknowledgement address; the original driver and Kaby Lake
register definition both use `0x130044`. Do not implement that tentative
alternative address.

The Kaby Lake register reference, volume 2c part 1, provides:

- Printed pages 542–543 (PDF 570–571): render/media acknowledgement defaults
  zero, 32-bit width, low 16 acknowledgement bits, reserved high half. Its
  message-register description uses high-half write masks and protects
  message-channel writes from non-GT sources. That does not authorize a CPU
  write to acknowledge its own request.
- Printed page 941 (PDF 969): GTSP1 at `0x130044`, low 16 bits programmed by
  GT with forcewake status, upper 16 scratch bits, default zero, soft reset.
  Do not incorrectly apply the render/media reserved-high-half rule here.
- Printed page 922 (PDF 950): legacy `0x130090` force-awake field is no longer
  used; it refers to the multiple-forcewake mechanism at `0xa188`.

Kaby Lake's separately published volume 13 contains only slice/die-recovery
material, not this handshake. The Skylake table is corroborating Gen9 protocol
evidence, not proof that all Skylake platform behavior applies to Comet Lake.
Use the pinned driver's `__gen9_fw_ranges` for the software's expected domain
map. Its ranges differ at some endpoints from the older manual; preserve the
distinction rather than silently merging them. Shadow-register exemptions
must also be considered before enforcing access gates.

## Required implementation boundary

A useful next component must keep request bits, actual domain readiness, and
acknowledgement state separate. Masked writes must preserve unselected bits;
domain readiness must govern acknowledgement and access, and withdrawal must
not discard outstanding work. The component must not report GPU work complete
merely because the wake handshake completed.

Before exposing a hardware reset or automatic power transition, establish its
applicable register semantics and outstanding-work rules. The inspected
sources do not establish exact request-register reset values, CPU write
handling for every acknowledgement field, power-up latency, or all reset
retention rules. An internal owner-driven readiness interface can be explored
without claiming those missing platform behaviors. Unsupported accesses must
remain explicit. Test masked set/clear, independent domains, delayed readiness,
fallback-bit isolation, withdrawal, access boundaries, and failure atomicity.

This work is independent of the physical PCI revision evidence gap, but does
not resolve it. It also does not supply a complete host bridge, MCHBAR, topology,
display, rendering, or firmware profile.

## Reproducibility

[Evidence JSON](gen9-forcewake-evidence.json) pins the source and documentation
files and records the original Gen9 domain map. Original source URLs are:

- [Probe](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/i915_driver.c)
- [Uncore](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/intel_uncore.c)
- [Register definitions](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/gt/intel_gt_regs.h)

The recorded map was checked for contiguous, nonoverlapping coverage of
`0x00000` through `0x3ffff`. This validates extraction, not hardware semantics
or driver execution. No runtime code changed, so the Windows suite and original
guest boots were not rerun. No new i915 initialization or DRM availability is
claimed. STRAP0 and ASF01 behavior is unchanged.
