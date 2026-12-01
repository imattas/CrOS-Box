# CML WHP GPU Attachment Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Attach the evidence-backed Comet Lake GPU PCI component to the native Windows WHP diagnostic owner and measure the original Hatch kernel's next dependency without fabricating hardware state.

**Architecture:** Add a separate opt-in `--cml-gpu-probe` profile beside VirtIO, AMD, and Kaby Lake. Route only BDF 00:02.0 PCI config and the documented BAR0/GMADR ranges to `cml_gpu_pci`; keep the default paths unchanged. Treat missing host-bridge, ACPI/VBT, interrupt, reset, and firmware contracts as explicit stops.

**Tech Stack:** C17/clang, Windows WHP, existing `cml_gpu_pci`, `cml_graphics_mmio`, `cml_gmadr`, `gen9_gtt_window`, and native regression scripts.

**Spec:** `docs/cml-gpu-pci.md` and the pinned Hatch/CML evidence documents it references.

## Global Constraints

- Do not modify original ChromeOS kernels, modules, root filesystems, firmware, or GPU ROMs.
- Do not synthesize undocumented CML registers, interrupt completion, reset success, ACPI/VBT data, or firmware behavior.
- Preserve Gumboz STRAP0/ASF01 and Eve inferred/default boundaries.
- Keep the CML profile opt-in; existing serial-login and VirtIO paths must remain unchanged.
- A guest run can report only the first observed unsupported operation; it cannot promote host tests to i915 or graphical completion.

## Review Focus

- BDF/PCI BAR routing must not steal NVMe or VirtIO addresses; test both matching and nonmatching BDFs.
- BAR memory-enable and GMADR bounds must gate accesses before any state mutation.
- PCI writes to unsupported configuration fields must fail and preserve state.
- Platform reset requests must remain explicit rather than being treated as GPU completion.
- The original Hatch image and command line must be hash-checked and reported separately from component tests.

### Task 1: WHP owner attachment (complete)

**Files:**
- Modify: `vmm/src/windows.c`
- Modify: `vmm/build-windows.ps1`
- Test: `vmm/tests/test_cml_gpu_pci.c` (extend owner-facing routing only if a standalone helper is extracted)

- [x] Add an opt-in `cml_gpu_probe` machine flag and initialize/destroy the existing CML window/device.
- [x] Route only 00:02.0 PCI config, BAR0 MMIO, and GMADR accesses to `cml_gpu_pci`; preserve all other dispatch order.
- [x] Add command-line validation and compile the CML source into the Windows binary.
- [x] Run focused component tests and the complete native suite.

### Task 2: Original Hatch diagnostic (complete boundary)

**Files:**
- Modify: `vmm/tests/test_eve_kbl_gpu.py` or add a dedicated Hatch test
- Create/modify: `docs/cml-whp-integration.md`

- [x] Run the unchanged Hatch kernel/image with the recorded command line and opt-in CML profile.
- [x] Capture PCI/MMIO/GGTT transactions, the first unsupported operation, reset behavior, and whether `/dev/dri` appears.
- [x] Do not claim i915 initialization, rendering, or graphical login unless the guest itself demonstrates them.

### Task 3: Documentation and publication

- [x] Record exact hashes, command line, profiles, logs, and result categories.
- [x] Commit only source, tests, and documentation; exclude generated images and temporary logs unless they are deliberate evidence artifacts.
- [ ] Push the follow-up commit and create a descriptive milestone tag.

The preassigned diagnostic is recorded in `docs/cml-whp-integration.md`; its
first guest stop is BAR0 offset `0x78000`, while the normal profile remains
unchanged and stops before MMIO because the guest does not assign resources.
