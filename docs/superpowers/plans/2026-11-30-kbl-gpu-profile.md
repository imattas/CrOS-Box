# Kaby Lake GPU Profile Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Expose an evidence-backed Kaby Lake Intel PCI function to an unchanged Eve kernel, with real BAR/GGTT state and explicit stops for unimplemented i915 registers.

**Architecture:** Keep the profile separate from AMD and VirtIO devices. A small PCI model owns the published Eve identity (`8086:591e`, revision `02`), command register, and 16 MiB BAR. BAR accesses route only to the already-tested Gen9 GGTT/flush components; unknown registers reject without fabricated values.

**Tech Stack:** C17, WHP PCI config/MMIO callbacks, existing Gen9 GGTT components, native Windows regression suite.

**Spec:** `docs/eve-gpu-identity.md`, `docs/eve-graphics-memory.md`, `docs/cml-graphics-mmio.md`.

## Global Constraints

- Do not modify the guest image, kernel, modules, firmware, or userspace.
- Use only the published Eve PCI identity and Gen9 BAR/GGTT evidence.
- Preserve explicit unsupported behavior for topology/fuse/register values.
- Do not claim i915 initialization or graphical login without guest logs.

## Review Focus

- PCI config sizing, relocation, and command gating must be atomic and tested.
- BAR addresses above the supported physical width must reject rather than alias.
- Unknown MMIO and unsupported widths must preserve output/state.
- GGTT writes and flush requests must retain real state across accesses.
- Guest integration must capture the first unsupported i915 access.

### Task 1: PCI identity and BAR model

**Files:** Create `vmm/include/kbl_gpu_pci.h`, `vmm/src/kbl_gpu_pci.c`, `vmm/tests/test_kbl_gpu_pci.c`; modify `vmm/build-windows.ps1`.

- [ ] Write failing tests for identity, revision, class, BAR sizing/relocation, command gating, GGTT access, flush, and unsupported MMIO.
- [ ] Run the focused test and observe the expected failure.
- [ ] Implement the minimal model using the existing Gen9 window.
- [ ] Run focused tests and the native build.

### Task 2: WHP diagnostic attachment

**Files:** Modify `vmm/src/windows.c`, `vmm/src/firmware.c`/ACPI only if required, and add `vmm/tests/test_eve_kbl_gpu.py`.

- [ ] Add an opt-in flag that exposes the KBL function at 00:02.0 without changing the existing VirtIO path.
- [ ] Route config/MMIO through the model and preserve explicit stop logging.
- [ ] Boot the unchanged Eve kernel and capture PCI/i915 progress and first unsupported access.

### Task 3: Documentation and validation

- [ ] Record exact image/kernel hashes, command line, PCI identity, first stop, and DRM result.
- [ ] Run the complete native Windows suite and commit only tested changes.
