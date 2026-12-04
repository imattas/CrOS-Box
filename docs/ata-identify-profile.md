# ATA IDENTIFY implementation dependencies

Initial audit at `c53da8d`; implementation follow-up below supersedes its
missing-command inventory. This remains component evidence, not an
original-driver trace or completed Link hardware profile.


## State-derived IDENTIFY implementation (2026-11-19)

ECh now returns a complete 512-byte PIO data-in response through the shared
AHCI command/PRDT/receive machinery. The virtual identity is explicitly
`CrOS-Box virtual SATA disk`, firmware `00000001`. Its printable ASCII serial
is assigned once by the owner before initialization and retained across
mode changes and device resets. Production assignment and persistence of
that serial remain part of the future disk-owner attachment; tests supply
stable fixture serials. Missing identity stops before publication.

Capacity comes from the 512-byte backend geometry. The legacy field saturates
at 0FFFFFFFh; the 48-bit field is capped at 0000FFFFFFFFFFFFh, including
rejection of exactly 2^48 sectors. Synthetic boundary tests serialize sizes
without claiming actual I/O against such large disks. Logical and physical
sectors are both 512 bytes. ATA strings are word-swapped and padded; the
integrity signature and checksum cover the complete response.

Words 63/88 project supported and currently selected MWDMA/UDMA modes;
word 59 projects the negotiated MULTIPLE count. Reset behavior uses existing
ATA state rather than a second identity-specific copy. The declared 48-bit
family, FLUSH and FUA commands are backed by existing implementations.
NCQ, SMART, security, volatile write cache, power management and software
settings preservation remain unadvertised. This is not a claim of complete
ACS-3 compliance: major/minor version words remain unreported.

Legacy geometry is a virtual compatibility translation: heads/sectors are
16/63 for capacities of at least 1008 sectors, otherwise 1/1; cylinders are
floor(capacity / (heads * sectors)), capped at 16383. Current CHS validity
stays clear and CHS I/O is not supported. No physical Link disk geometry
or manufacturer identity is inferred. The original driver's version fallback
can issue 91h INITIALIZE DEVICE PARAMETERS: the model returns a real ABRT
error FIS, preserves device state and requires normal AHCI error recovery.
It does not pretend to implement obsolete geometry programming. The pinned
original driver tolerates that specific ABRT and rereads IDENTIFY.

Permanent tests cover payload fields, checksum, capacity boundaries, selected
mode changes and COMRESET defaults. The PCI/MMIO test executes ECh, EFh mode
selection, ECh revalidation, 91h ABRT, ST-clear recovery and another identical
IDENTIFY; it checks actual DMA bytes, completion status and interrupts, and
rejects a receive-buffer alias without memory or media mutation.

The original Link kernel still has an early CPU/MSR blocker, and production
WHP AHCI attachment remains unfinished. These tests cannot establish L1
(original AHCI driver binding), L2 (disk/GPT discovery), or L3 (verified root
mount). Full Windows validation for this change is recorded separately below.

## Legacy PIO implementation follow-up

The AHCI command dispatcher now handles 20h/30h/C4h/C5h through the existing
PIO setup/data/completion implementation. Legacy taskfiles combine DEVICE's
low nibble with the low 24 LBA bits and interpret zero count as 256 sectors.
Nonzero upper taskfile bytes stop explicitly; requests crossing the 28-bit
limit publish IDNF/TFES before payload DMA/media effects, after validating
completion storage. This does not implement CHS addressing.
The EXT-semantic device helper receives a normalized count of 256 for a
legacy zero count, preserving the distinct EXT zero=65,536 interpretation.

MULTIPLE transfers use the device's negotiated block size and retain the
existing disabled-mode ABRT behavior. Reads fetch actual backend bytes;
writes gather the PIO payload, write and flush the backend, then publish
completion. General media-error classification remains unfinished; failures
retain the existing explicit stop/progress-error behavior, not a fabricated
ATA success. These additions remove the missing opcodes identified below,
but do not finish IDENTIFY, a disk identity profile or original-driver discovery.

The permanent `test_ahci_pio28.c` covers all four commands at counts 1, 3
and zero, including final partial MULTIPLE blocks, actual persisted bytes,
PRDBC, PIO/D2H interrupt causes, upper-field and direction rejection,
28-bit wrap, DEVICE-nibble interpretation, short PRDT and disabled MULTIPLE.
Final full native Windows validation passed with exit 0 and the final success
marker in `logs/native-suite-ahci-pio28-final.log` / `.exit`. That run includes
the capacity fix described below and all new regressions. The earlier
`native-suite-ahci-pio28` run used pre-fix binaries and is not final evidence.

Review also exposed an inherited write-path capacity check occurring after
PIO publication. The shared PIO path now checks capacity before publishing;
regressions cover legacy SECTORS/MULTIPLE and EXT writes crossing the actual
backend boundary. Actual I/O failures after a valid preflight remain distinct
and may still report partial progress as documented above.

## Version reporting changes the original driver's path

The pinned Link kernel's `ata_dev_read_id` checks the reported major ATA
version after reset. A value below 4, or missing LBA capability, causes
`ata_dev_init_params(dev, id[3], id[6])` followed by another IDENTIFY.
That helper rejects heads outside 1-16 or sectors outside 1-255 before
issuing a command. A clean device ABRT response to INITIALIZE DEVICE
PARAMETERS is accepted, but an emulator stop or invented success is not.
The retry clears the post-reset flag, so this is not an infinite retry.

ACS-3 section 7.12.7.38 permits word 80 to be 0000h or FFFFh without claiming
major-version compliance. Setting a version bit specifically to avoid the
driver's legacy path would still claim that version's compliance. Leaving
version unreported is not a free bypass either: it requires a coherent
legacy-geometry policy and a real response to opcode 91h. Neither is selected
or implemented by this audit. No physical Link disk identity is inferred.

## Capability projection must match executable behavior

| Identity fields | Evidence and implementation consequence |
| --- | --- |
| 47 and 59, MULTIPLE blocks | ACS-3 7.12.7.15/.21 relates these to READ/WRITE MULTIPLE and their EXT variants. `multiple_count` and C6h negotiation exist, but the AHCI dispatcher lacks C4h/C5h. Implement those before projecting the full MULTIPLE capability. Disabled count must remain distinguishable from the maximum. |
| 49, 50, 53 | ACS-3 7.12.7.17/.19 specifies SATA capability/validity bits. Do not reuse a PATA identity without applying the SATA requirements. |
| 63 and 88, DMA modes | Supported masks are distinct from selected modes. SATA requires MWDMA support bits 111b and UDMA support bits 5:0 equal 3Fh; enabled bits must project the current `transfer` state, including changes and resets. Do not set every enabled bit. |
| 64-68, PIO/timing | SATA specifies PIO support bits 11b and 0078h in words 65-68. These are documented interface values, not measured host timing. |
| 60-61 and 100-103, capacity | Derive sectors from the actual 512-byte backend geometry. The 28-bit field saturates at 0FFFFFFFh, not 10000000h. Link prefers the 48-bit capacity when its capability is valid. Validate bounds before any guest publication. |
| 76, 78, 79, SATA | Reflect the selected Gen1 link and implemented features. Do not claim NCQ, device power management or software-settings preservation merely because the transport is SATA. |
| 80 and 81, version | Unreported values have defined meanings; version claims need a command/feature compliance audit. The original driver's fallback described above must be accounted for. |
| 82-87, command sets | Project only established support and enabled state. In particular, do not claim a volatile write cache, security, SMART or power management absent from the device model. |

Normal 28-bit PIO READ/WRITE SECTORS (20h/30h) are also absent from the AHCI
dispatcher. The existing 24h/34h path cannot be aliased blindly: legacy
commands use the device-register LBA nibble, an 8-bit count with zero meaning
256 sectors, and a 28-bit address limit. The existing PIO device helper uses
16-bit EXT semantics, where zero means 65,536 sectors. A legacy adapter must
normalize and range-check before DMA or media effects.

## Next implementation sequence

1. Legacy PIO forms (20h/30h/C4h/C5h) are implemented in the follow-up above,
   using the existing actual backing I/O and PIO completion machinery.
   Preserve their count, LBA, direction and MULTIPLE-block regressions.
2. Define the complete virtual disk identity, including version and legacy
   geometry policy, and account for every advertised command/feature.
3. Project the 512-byte IDENTIFY payload from that identity and current ATA
   state; connect ECh through the existing PIO data-in path. Test mode changes,
   reset defaults, capacity limits and guest metadata alias rejection.
4. Once the CPU and production AHCI attachment prerequisites are resolved,
   capture original-driver IDENTIFY, mode selection and revalidation. Keep
   L1 binding, L2 disk/GPT discovery and L3 verified root mounting separate.

## Pinned evidence

The audit rechecked these local SHA-256 values:

- `downloads/link-drivers-ata-libata-core.c`:
  `3a4adacfad3dafc34061afaa3d7c9f717077b47c9a63745da08e1f7ae6487247`.
  [Original kernel source at 4e8877d9](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/4e8877d9fb53d62ccb8f1be73f3d11452f6fb495/drivers/ata/libata-core.c):
  `ata_dev_read_id`, `ata_dev_init_params`, `ata_id_n_sectors`.
- `downloads/t13-acs3-r5-harvard.pdf`:
  `0c9d5df45937f975bf58835065dd3d56b635f0e2ae71ec96930437d2e5c3bf35`.
  [Preserved T13/2161-D revision 5](https://read.seas.harvard.edu/cs161/2024/pdf/ata-atapi-8.pdf),
  October 28, 2013; section 7.12 and the command sections referenced above.
  The URL's filename does not describe the document's actual revision.

The remote kernel page was unavailable through the web tool during this
audit; the inspected pinned local copy matches the previously recorded hash.
No runtime implementation, guest image or guest binary changed. No regression
suite was rerun for this documentation-only audit.

Final validation: the full native Windows suite completed with exit 0 and
its final success marker in `logs/native-suite-ata-identify.log` / `.exit`.
This includes both new permanent tests and the retained original-guest
regressions. Implementation and tests were unchanged during the run.
No Link AHCI driver binding, disk discovery or root mount is established.
