# Original Link firmware BAR helper against the AHCI model

The WHP probe executes original Link firmware instructions at 10DE7Ah through
10DEDCh. Static disassembly matches the published `pci_moving_config32`
algorithm: read/save, write all ones, read, write zero, read, restore, and
return the XOR of the two probe readbacks. Calls alternate between the original
read32 helper at 10EC67h and write32 helper at 10ED08h. This source correspondence
does not depend on assuming matching source and binary build revisions.

The Python runner extracts the stage from the original hash-pinned AP image,
checks its complete hash, disassembles the bounded helper, and records its bytes
and decoded instructions. The C harness maps that unchanged stage at 100000h.
It calls the helper separately for each BAR with the original static SATA
device pointer 13EFECh. Only the external stack and HLT return sentinel are
synthetic. This is function-level execution, not execution from reset.

Original PCI helpers emit CF8/CFC accesses for bus 0, device 1Fh, function 2.
The harness routes each config read/write to `ahci_pci_config_read/write`.
It does not substitute an expected readback trace. Unexpected ports, widths,
directions, address order, write values, or unsupported model accesses fail.

Each of the six calls must perform six data transactions: save read, all-ones
write/read, zero write/read, restore write. It must then return with the
expected writable mask, restored BAR, unchanged original stage, restored stack
and preserved EBX/ESI/EDI/EBP. The expected masks are test assertions on the
returned result, never injected into guest registers as the helper result.

The component fixture uses one SATA port, BAR4 at C000h, and a 4 KiB BAR5 at
D0000000h. These are explicit test settings, not a measured Link firmware
handoff profile. There is no ATA I/O, disk discovery, complete PCI scan,
expansion-ROM probe or firmware-managed kernel handoff in this test.

Run `python tests/test_link_bar_callback.py` after building Windows tools.
The test is also compiled/run by `scripts/build-windows.ps1`, reached by the full
Windows regression suite. The runner imposes a ten-second external timeout,
invalidates any earlier success before starting, records partial timeout
output, and reports failures. Evidence is in `logs/whp-link-bar-probe.json`
and `.log`, including executable/source/image/helper/output hashes.

Original AP SHA-256:
`3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90`.
Expanded stage SHA-256:
`eb0e40351220b2b42f9ea7c8958714dc916f55d0f14e1914f05f0a4b36553a88`.
Published source algorithm is preserved in
`downloads/link-published-src-devices-pci_device.c`, with provenance in
`docs/link-subsystem-source-inventory.json`.

This establishes original firmware instructions interacting successfully with
the shared configuration model. Link's original kernel still stops earlier
at HWCR; its AHCI driver bind, disk/GPT reads, and root mount remain unproven.

Validation: the focused original-code probe passed. The full Windows suite
then finished with exit 0 and its final success marker in
`logs/native-suite-link-original-bars.log`; the adjacent `.exit` file records
status, and its wrapper was confirmed terminal.
