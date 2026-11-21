# Hatch GPU identity: source matching, not physical identity

The original Hatch kernel at `a4b7ca125cbd` expands
`INTEL_CML_U_GT2_IDS` to Intel device IDs `9b41`, `9bca`, and `9bcc`.
The vendor is `8086`; subsystem vendor/device are wildcards. The class is
`030000` with mask `ff0000`, so this table tests the display base class,
not exclusively the VGA subclass. `i915_pci.c` maps these entries to
`cml_gt2_info`: `INTEL_COMETLAKE`, `GEN9_FEATURES`, GT2.

Primary sources, pinned to the original kernel revision:

- [Device table macros](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/include/drm/i915_pciids.h)
- [Device information and mapping](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/i915_pci.c)
- [Stepping initialization](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/intel_step.c)

The stepping initializer has no dedicated Comet Lake revision table. Its
no-table path returns without assigning a stepping from such a table. This
does **not** establish that every PCI revision is valid or ignored elsewhere
in the driver. None of these sources establishes a physical Helios device's
PCI revision, subsystem IDs, fuse state, or topology.

## Reproduction and validation scope

Run `python vmm/tools/audit_hatch_gpu_identity.py` from the repository root.
It requires Python, clang, and the three original files in `downloads/`,
named `hatch-i915_pciids.h`, `hatch-i915_pci.c`, and `hatch-intel_step.c`.
Download the linked Gitiles files with `?format=TEXT` and base64-decode them.
The tool rejects any SHA-256 mismatch before compiling a temporary harness.

The harness compiles the entire unchanged original ID header. A host-side
matching helper checks all 65,536 device IDs under four vendor/class inputs:
Intel VGA, Intel other-display, AMD VGA, and Intel network. All **262,144**
comparisons passed. Subsystem wildcard values and entry count are also checked.
This executes original table macros, **not** Linux PCI enumeration or the
original i915 probe. Platform and stepping findings are static source checks.
Machine-readable results are in [the evidence file](hatch-gpu-identity-evidence.json).

## Integration consequence

The existing Gen9 memory components are generation-compatible with these
driver entries, but this audit does not establish a complete device profile.
Intel datasheet 615212-003 section 4.2 lists 3Exx graphics IDs rather than these
CML IDs; do not resolve that discrepancy by inventing a Helios register value.

Next establish an internally consistent PCI revision, topology/fuse,
ROM/VBT, and chipset profile before attaching an Intel PCI function. The
memory adapters alone do not provide power management, forcewake, interrupts,
display, or rendering. Independently documented work on those contracts can
continue without claiming physical Helios equivalence.

No virtual hardware or guest files changed in this audit. No guest was booted,
and no i915 initialization, DRM node, or graphical login was demonstrated.
The full native suite was not rerun for this source-only tool/documentation
change; the prior device-model validation remains the suite recorded for
`aee9323` in `logs/native-suite-gen9-tiling.log`. Gumboz STRAP0 and firmware
ASF01 stops remain unchanged.
