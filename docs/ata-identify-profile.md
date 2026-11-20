# ATA IDENTIFY implementation dependencies

Audit at `c53da8d`. This is a source-backed implementation contract, not a
new IDENTIFY response, original-driver trace or completed disk profile.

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

1. Complete the legacy PIO forms (20h/30h/C4h/C5h) with the correct count,
   LBA, direction, MULTIPLE block and reset behavior. Reuse the existing
   actual backing I/O and PIO completion machinery.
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
