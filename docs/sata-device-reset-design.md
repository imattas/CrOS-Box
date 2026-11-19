# SATA device reset implementation design

This is implementation work remaining, not a claim that reset currently works.
Source provenance is in `ata-reset-source-inventory.json`. The full SATA 3.0
Gold PDF is now available locally, removing the previous document-access gap for
software reset. Physical Link controller identity remains unresolved.

## Verified transport requirements

SATA 3.0 section 11.3, pages 438–439: assertion, diagnostics, pending status and
idle are distinct phases. A command FIS cannot release asserted reset. Only the
control FIS clearing SRST does so. Diagnostics select success or failure status;
idle follows transmission. For a non-PACKET device, signature count/LBA-low are
1 and LBA-mid/high are 0. Successful diagnostics report error 1; failure permits
0 or 2–127. Status bits 6:4 are device-specific, not a universal ready constant.

Section 13.1.1, page 471: the host toggle interval does not establish a minimum
device-side FIS arrival interval. Do not reject back-to-back reset FISes.

## Planned ownership

`ata_device` should own the borrowed disk backend, selected capability profile,
device settings, reset phase and pending diagnostic result. AHCI should own its
registers, DMA buffers, command slots and interrupt state. Neither layer should
clear the other's state by zeroing an aggregate structure.

The device's command entry point must gate `ata_disk_execute` on lifecycle state.
While reset is asserted, command fields cannot reach disk I/O. The existing
`ahci_command` snapshot provides the command/control distinction and control byte.
An ordinary control write while idle must not manufacture a reset completion.

Reset work must initialize the modeled device and validate its actual backing
storage. Define these diagnostics explicitly for the virtual disk; do not claim
to reproduce a manufacturer's internal physical-drive self-test. A failure must
remain failure when constructing the pending result. This is separate from ATA
command I/O errors and HBA DMA faults.

Pending status must remain available until the controller accepts it. Acceptance
must follow successful completion-area validation/publication. Polling or reading
a property must not consume the result. A reset generation must invalidate old
pending work and acknowledgements, including after a new reset has reached the
same phase.

Select status/profile defaults explicitly as virtual-device choices. Do not label
them observed Link disk values. Capability advertising and IDENTIFY must agree
with these settings before guest attachment. Power-on, COMRESET and SRST need
separate settings-preservation policies.

## Tests required before attachment

- Feed the original driver's assert/deassert snapshots through the device layer;
  verify no disk operation occurs during assertion or pending diagnostics.
- Send a command FIS during assertion and confirm it cannot release reset.
- Exercise repeated assertion and immediate deassertion without a fabricated
  minimum device-side delay.
- Fail real backend validation and verify no success result is published.
- Delay status acceptance; repeated inspection must preserve the pending result.
- Reset with pending work, then reject stale completion/acknowledgement tokens.
- Verify each implemented setting's preservation independently from media data.
- Integrate signature/status publication with AHCI and run original guest
  discovery. Component state tests alone do not establish this final step.

The full controller and disk model remain incomplete. The next implementation
can use the recovered transport source directly instead of repeating PDF searches.
