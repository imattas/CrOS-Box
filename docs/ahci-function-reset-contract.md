# Function-reset contract before capability discovery

Intel 326776-003 section 5.16.6 (PDF page 204) defines a distinct function
reset. After initiation, configuration, I/O and memory requests must not be
claimed; outstanding completions are still accepted. All configuration, I/O,
memory and internal state resets unless its register description specifies an
exception. Software must wait at least 100 ms before accessing the function.
This software wait is not evidence that hardware must spend exactly 100 ms
resetting, nor may reads complete the reset as a side effect.

The preserved extract `downloads/intel-sata-flr-contract.txt` includes the
functional section and relevant register descriptions. Comparing those rules
with the currently implemented state gives this reset-domain checklist:

| State | Function-reset requirement |
| --- | --- |
| PCI Command, BAR4/LBAR, BAR5/ABAR | Reset to their documented defaults |
| MSI enable, address and data | Reset to their documented defaults |
| AHCI I/O index | Reset to zero |
| PMCS power-state field | Reset to D0 |
| PMEE and PMES | Preserve; section 14.1.29 explicitly excludes these bits from FLR |
| CAP, PI and CAP2 | Preserve; sections 14.4.1.1, 14.4.1.4 and 14.4.1.8 explicitly exclude FLR |
| Command-list and FIS receive DMA bases | Sections 14.4.2.1–4 exempt controller reset and specify Undefined defaults; do not assume a zero FLR value or reuse HR retention without resolving the reset terminology |
| Subsystem identity and interrupt-line register | Preserve; their register descriptions exclude FLR |
| PCS | Preserve; section 14.1.35 excludes FLR |
| MAP | Preserve only the fields specifically excluded by its definition |
| SATACR0 next-capability pointer | Preserve its documented FLR-exempt field |

The source hashes, exact revision, extraction pages and scan boundaries are
recorded in `docs/ahci-function-reset-source-inventory.json`. DMA-base defaults
are explicitly Undefined in the datasheet; this audit does not select a value
for them after FLR.

The existing `ahci_hba_reset_registers` implements AHCI HR's register phase,
which deliberately retains command-list and FIS bases. The PCI adapter has no
function-reset blackout state and no function-reset operation restoring its
BAR/command/MSI state. Therefore exposing FLR by merely forwarding a request
to the existing HBA reset would violate the contract. A separate operation must
coordinate these domains, pending transactions, PHY/ATA lifecycle and decoding.
This audit does not establish the PHY sequence merely from the register reset
rule; that part must be validated when implementing the operation.

The capability identity also depends on GCS.FLRCSSEL: section 14.1.40 gives
standard ID 13h for zero and vendor-specific ID 09h for one. Its headline
default of 0009h must not override this conditional definition. FLRCLV's
headline default is `xx06h`, so it does not establish a complete capability
value. The standard-format FLR/TXP fields are write-once and survive FLR.
No undocumented default bits have been selected for a Link profile.

The pinned Link southbridge source directory was retrieved at coreboot commit
`4bef46f6aa2be4e5ede97541673685ff6e1c3795`. Inspection of its 31 C/header files
found no explicit programming of these FLR capability fields. This is a bounded
source inspection, not proof that no other firmware stage changes them and
not a hardware register observation. The SATA initialization function does
program mode, port enables, capabilities and other state, so reset-time values
must not be conflated with firmware-to-kernel handoff values.

No device implementation or capability advertisement changed in this audit.
The next implementation needs a distinct function-reset lifecycle with tests
for inaccessible configuration while pending, reset-versus-retention domains,
pending work, and coherent PHY/device recovery. The original Link kernel CPU
blocker and storage-discovery gates remain unchanged.

## Priority relative to first disk discovery

`docs/link-ahci-probe-reset-audit.json` pins the original kernel source paths.
Its `ahci_pci_reset_controller` calls AHCI reset and then reads/configures Intel
PCS at PCI offset 92h. It does not call PCI function reset. The inspected PCI
enable functions also have no direct FLR call, although their platform callbacks
and fixups have not been exhaustively audited. Full FLR must therefore not be
treated as a proven prerequisite for first storage discovery. Its separate
lifecycle remains required when the guest actually invokes it; capability
fields must not be hidden or falsified to bypass it.

The immediate integration work remains coherent PCI discovery and PCS ownership,
plus resolution of the independently observed pre-storage CPU stop. This audit
does not establish that every boot, resume or error-recovery path avoids FLR.
