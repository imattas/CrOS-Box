# Partial non-IDE PCI capability metadata

The optional `ahci_pci_bind_capabilities` binding supplies documented metadata
for the existing MSI, power-management and indexed-I/O implementations. It
requires those implementations (including wake state) to be bound first and
rejects binding after PCI command/interrupt programming or during reset.
It does not attach AHCI to WHP or supply a complete enumeratable PCI profile.

## Published contract

Intel 7 Series/C216 datasheet **326776-003**, sections 14.1.19, 14.1.27–28
and 14.1.38–41, PDF pages 569, 581–582 and 591–592, specifies:

| Offset | Supported metadata |
| --- | --- |
| 34h | Capability pointer 80h (byte access only) |
| 80h | Existing MSI implementation, next pointer 70h |
| 70h | PM ID 01h, next A8h, capability word 4003h |
| A8h | SATA capability DWORD 0010B012h at binding |
| A9h | SATA next pointer: read/write-once, initially B0h |
| ACh | SATA indexed-register location DWORD 00000048h |
| B0h | ID 13h if GCS bit 12 is clear, otherwise vendor ID 09h |
| B1h–B2h | Next pointer zero, length six |

The owner supplies a fixed, coherent non-IDE GCS snapshot. Dynamic GCS/IDE
transitions are not implemented. This binding does not establish which GCS
value original Link firmware ultimately chooses.

Only documented metadata bytes are served. **B3h remains unknown**: the
datasheet's `xx06h` is not evidence for zero flags/version. Reads or writes
including B3h stop unsupported, including a DWORD at B0h or word at B2h.
No FLR operation or hardware reset timing is synthesized.

The first write containing A9h consumes its write-once latch even if the
value is unchanged. Writes affecting only read-only bytes do not consume it.
Other metadata writes have no effect. Guest-written NEXT values are retained;
the host does not terminate the default list to conceal the FLR dependency.
AHCI controller reset preserves the metadata and write-once latch. Full
platform reset and FLR lifecycle remain outside this binding.

## Original-kernel dependency

The pinned Link kernel's `pci_create_capabilities_sysfs` calls
`pci_probe_reset_function`. Its generic reset probe can reach `pci_af_flr`,
which reads the AF capability byte **before** checking `probe` and returning
without a reset. Earlier device-specific or PCIe methods may short-circuit
that path. Vendor ID 09h is not the AF capability ID.

Thus, absence of an actual FLR in the AHCI driver's initialization does not
establish that B3h goes unread during PCI initialization. The source audit
and hashes are in [link-ahci-probe-reset-audit.json](link-ahci-probe-reset-audit.json).
This is a bounded source finding, not evidence of a guest transaction.

## Verification and limits

`test_ahci_capabilities.c` checks both documented ID formats, the complete
metadata header chain, read-only fields, unknown-byte and invalid-width-value
stops, atomic rejection, first-write byte/word/DWORD behavior, same-value
latching, and retention through a guest GHC.HR write. It is registered in the
native Windows regression suite.

Identity and the complete board profile remain unfinished. The bound PCI
Status subset is documented in [ahci-pci-status.md](ahci-pci-status.md). The WHP
Link boot still stops at the earlier unsupported AMD HWCR MSR access before
storage discovery. No original Link AHCI bind, disk/GPT read, or root mount
is demonstrated by these component tests.

The local datasheet is `downloads/intel-326776-003.pdf`, SHA-256
`558cbf7e82b9f5ae2dfd366ce9e26b1edb646bc93e3a102be4a6d3799e60fded`.
Its existing SATA configuration extract contains the cited register tables.
