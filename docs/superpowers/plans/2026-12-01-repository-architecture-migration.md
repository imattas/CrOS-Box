# CrOS-Box Repository Architecture Migration Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Add a scalable board/device/firmware architecture and machine-readable support manifests without breaking the existing native Windows build, then continue GPU work from the preserved compatibility root.

**Architecture:** Board manifests own board identity, hardware profiles, evidence, and unsupported contracts. Device and firmware directories document ownership boundaries while the existing `vmm/src`, `vmm/include`, and `vmm/tests` tree remains the compatibility build root during staged migration. Later source moves can be made one device family at a time with focused build gates.

**Tech Stack:** JSON manifests, Markdown architecture/evidence docs, C17/Clang, PowerShell, Python unittest, native Windows WHP.

**Spec:** User-provided migration request in `Pasted text.txt` (repository attachment, 2026-12-01).

## Global Constraints

- Preserve current Git history, remote, branch, and user-created untracked files.
- Do not modify Google guest kernel, root filesystem, firmware, drivers, or userspace.
- Preserve explicit stops for NBIO STRAP0, VRAM mode, ASF01, Intel topology/DFSM/reset, and missing UDL transport.
- Do not commit generated images, downloaded/proprietary firmware, temporary logs, or secrets.
- Do not claim graphical login without original unmodified guest evidence.
- Every structural change must leave `vmm/build-windows.ps1` and `vmm/test-windows.ps1` usable.

## Review Focus

- Manifest statuses must not imply guest integration when only component tests exist; validate with a matrix test.
- Board-specific hardware must not leak into generic device ownership; validate manifest device references.
- Existing source paths must remain buildable during staging; run both Windows suites.
- Proprietary/downloaded artifacts must stay outside source ownership directories; validate path policy.
- Unsupported contracts must remain explicit and machine-readable; validate required blocker fields.

### Task 1: Inventory and architecture contract

**Files:**
- Create: `docs/repository-architecture.md`
- Create: `docs/repository-migration.md`
- Create: `boards/README.md`, `devices/README.md`, `firmware/README.md`, `profiles/README.md`, `tests/README.md`
- Test: `vmm/tests/test_repository_layout.py`

- [ ] Record the current compatibility roots, ownership rules, artifact exclusions, and staged migration policy.
- [ ] Add a test that asserts required directories exist and source/build roots remain present.
- [ ] Run the layout test and confirm it passes.

### Task 2: Board manifests

**Files:**
- Create: `boards/gumboz/board.json`
- Create: `boards/eve/board.json`
- Create: `boards/hatch/board.json`
- Create: `boards/link/board.json`
- Create: `profiles/manifests/schema.json`
- Test: `vmm/tests/test_board_manifests.py`

- [ ] Encode board codename, CPU backend, PCI/GPU/storage/EC/TPM/firmware profiles, evidence sources, hashes when known, and explicit unsupported contracts.
- [ ] Use statuses only from `implemented`, `component-tested`, `guest-integrated`, `evidence-blocked`, and `unsupported`.
- [ ] Validate every manifest against the schema and require blocker declarations for nonfunctional graphics or firmware paths.
- [ ] Run the manifest tests.

### Task 3: Device and firmware ownership indexes

**Files:**
- Create: `devices/cpu/README.md`, `devices/pci/README.md`, `devices/nvme/README.md`, `devices/ahci/README.md`
- Create: `devices/virtio_gpu/README.md`, `devices/i915/README.md`, `devices/amdgpu/README.md`, `devices/tpm/README.md`, `devices/ec/README.md`
- Create: `firmware/interpreter/README.md`, `firmware/vboot/README.md`, `firmware/verified_boot/README.md`
- Create: `profiles/manifests/device-index.json`
- Test: extend `vmm/tests/test_repository_layout.py`

- [ ] Map each reusable device family to its current `vmm/src` and `vmm/include` implementation paths and test entry points.
- [ ] Map board-specific behavior to manifests rather than moving source blindly.
- [ ] Mark unresolved interfaces explicitly and keep generic/device-specific boundaries documented.
- [ ] Run layout and manifest validation.

### Task 4: Test ownership indexes

**Files:**
- Create: `tests/component/README.md`, `tests/board/README.md`, `tests/guest/README.md`
- Create: `tests/test-index.json`
- Test: extend `vmm/tests/test_repository_layout.py`

- [ ] Classify existing component, board, and guest tests by path without duplicating test files.
- [ ] Record the authoritative commands for focused GPU tests, the native build suite, and the full Windows wrapper.
- [ ] Validate every indexed test path exists.

### Task 5: Validate and commit migration

- [ ] Run `git diff --check`, focused UDL/VirtIO/i915/AMDGPU tests, `vmm/build-windows.ps1`, and `vmm/test-windows.ps1`.
- [ ] Commit only structural files in a migration commit.
- [ ] Push the migration commit to `origin/windows-native`.
- [ ] Continue GPU implementation in a later commit, preserving the migration boundary.
