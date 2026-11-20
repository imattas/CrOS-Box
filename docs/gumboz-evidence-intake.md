# Gumboz GPU evidence intake

Purpose: evaluate new published or matching-board evidence for a coherent GPU
profile. This document is not a hardware capture tool and does not authorize
outreach, firmware changes or speculative MMIO operations. No matching-board
capture has been obtained by CrOS-Box.

## Identity and provenance

For an observation, retain the board code name, product/SKU and hardware revision,
processor identity (including CPUID signature when available), GPU PCI vendor,
device, revision and subsystem IDs, ChromeOS build, kernel version, and AP/EC
firmware versions. Retain available firmware/ROM hashes and how the ROM was
obtained. A CBFS lookup name is not the observed PCI identity.

Record the source URL or original supplied artifact, collection date, collection
tool/version or exact read procedure, and hashes of the unedited artifacts.
Missing identity details remain explicit unknowns; a related board is supporting
evidence, not automatically the same target. Serial numbers and account data are
not needed for this comparison.

## NBIO observation

The required datum is the complete 32-bit RCC_DEV0_EPF0_STRAP0 value, with its
register identity, access width, address calculation, actual mapped BAR/base or
indirect access path, and execution phase recorded. Retain the raw bytes/value
before extracting bits 27:24. Record whether the driver was initialized and
whether the observation followed cold boot, warm reboot or resume.

`0xD10034BC` is the current emulator's guest physical address, not a portable
physical Chromebook address. The known register offset is `0x34BC`; a physical
capture must establish its own applicable mapping. Do not use the emulator's
address as a command to read an unrelated machine.

A PCI revision byte, driver-converted external revision, four-bit NBIO internal
revision, ROM suffix and whole STRAP0 word are distinct evidence. Keep them
separate. Repeated observations can establish reproducibility for the recorded
configuration, but one value does not establish reset behavior, writable fields
or applicability to every Gumboz variant.

## Memory and firmware contracts

Record observed BAR assignments/sizes, memory reservation/layout and ROM pairing
when available. Those observations support a profile, not a complete memory
controller implementation. For MM_INDEX/MM_DATA/MM_INDEX_HI behavior, evidence
must distinguish address encoding, data effects, enable/gating state, access
width, out-of-range behavior and reset transitions. A field mask or a successful
driver transaction alone cannot settle all of these.

ASF01, FLEX_RATIO and DPR evidence belongs to separate board/register records.
A GPU readout does not resolve those firmware interfaces. Do not combine their
values or state transitions across AMD and Intel profiles.

## Admission into the project

1. Preserve the raw artifact and hash; verify the source and applicable identity.
2. Compare it with `gumboz-hardware-profile.json`, explicitly recording matches,
   differences and unknowns. Keep observations separate from inferred candidates.
3. Update only the fields the evidence establishes. Review coupled PCI, ROM,
   CPUID and driver-IP choices before selecting an executable profile.
4. Implement established behavior with component tests, then run the original
   driver and retain its next genuine failure or successful initialization.
5. Run the full Windows suite for device-model changes, preserving serial login.
   Require actual DRM/KMS and graphical output before changing functional status.

Until such evidence is available, STRAP0 remains unknown and its explicit stop
remains enabled. The existing serial-login baseline is a separate demonstrated
configuration and does not depend on promoting the experimental GPU profile.

## Reproducible reference inventory

Run from the repository root:

```powershell
.venv-tools/Scripts/python.exe vmm/tests/test_gumboz_evidence_inventory.py
.venv-tools/Scripts/python.exe vmm/tools/inventory_gumboz_evidence.py > logs/gumboz-evidence-inventory.json
```

The inventory embeds the current hardware-reference profile, its SHA-256, source
URLs, expected and actual artifact hashes, and every profile field still marked
unknown. It verifies the optional source archive separately. Output is stable
for identical inputs and contains no copied firmware or source-document bodies.
It does not download references or read physical hardware. The original raw
artifacts must remain available separately for independent examination.

Exit 0 means all listed artifacts match their supplied hashes; exit 1 means an
artifact is missing or mismatched; exit 2 means invalid input or a read failure.
Hashes establish consistency with the manifest, not source authenticity or
hardware applicability. The report never authorizes an executable GPU profile,
even when all profile fields have values. Admission still requires the review
above. Paths outside the supplied repository root are rejected.

Validation on 2026-11-20: six bookkeeping/CLI tests pass, covering integrity,
missing/mismatched artifacts, separate archive verification, non-promotion of
filled values, invalid input/paths, exit codes and deterministic output. The
current inventory verifies all six archived artifacts from five sources.
No new matching-board observation was acquired. Exact STRAP0, PCI revision,
subsystem identity, UMA configuration and executed ROM pairing remain unresolved.

This tooling-only change does not alter a virtual device or guest software;
the Windows/serial-login suite was not rerun for it. It provides neither new
guest-integration evidence nor additional graphics functionality. The next
graphics dependency remains a traceable matching-board observation with the
identity, boot phase and methodology specified above, or authoritative
documentation establishing those exact contracts. Existing unrelated device
engineering can proceed independently.
