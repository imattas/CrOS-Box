# PCI Status for the partial non-IDE adapter

Intel 326776-003 section 14.1.4 (PDF page 572) defines the SATA function's
PCI Status at 06h–07h, default 02B0h. The existing capability binding now also
enables Status byte/word accesses and combined Command/Status DWORD accesses
at 04h. Without that binding the old explicit-stop behavior is retained.

The fixed fields report DEVSEL timing 01, fast-back-to-back capability, 66 MHz
capability, and capability-list presence. These are the documented PCI fields,
not a claim about emulated bus throughput or a complete Intel PCI identity.

INTS reflects the AHCI pin-interrupt request before PCI Command's Interrupt
Disable gate. MSI mode and D3hot suppress pin requests; returning to D0 exposes
a retained pending request. Reads do not acknowledge interrupts. Writing INTS
does not clear AHCI interrupt causes.

The serialized bus owner may report an actual interface parity error or master
abort through `ahci_pci_report_error`, setting DPE or RMA. No runtime bus owner
is attached yet. ATA errors, invalid PRDTs, failed host callbacks and unsupported
emulator accesses are not automatically translated into PCI errors. Events in
D3hot or after an MSI-delivery fault are rejected by this partial owner contract.

W1C writes use only the written byte lanes and documented mask B100h. DPED
has no event source in this subset: its required PCI Command parity-response
bit remains unsupported. The reserved W1C bit 12 has no invented setting event.
Other reserved/read-only fields cannot be set by writes. A combined DWORD
write clears Status only after Command validation and engine-stop preflight
succeed. AHCI HR retains PCI error latches; FLR/platform reset remains separate.

`test_ahci_status.c` covers fixed readback, error events, byte-lane W1C,
read-only interrupt status, Interrupt Disable independence, MSI, D3hot/resume,
HR retention, invalid accesses, and combined write rejection. The busy-engine
case uses explicitly synthetic component state to verify atomic rejection;
it is not a trace of Google's driver. The test is registered in the Windows
suite.

Source: `downloads/intel-326776-003.pdf`, SHA-256
`558cbf7e82b9f5ae2dfd366ce9e26b1edb646bc93e3a102be4a6d3799e60fded`,
with register text in `downloads/intel-326776-003-sata-config.txt`.

This removes another configuration-space gap. It does not resolve Link's
earlier HWCR MSR stop, the unknown AF capability byte, remaining PCI identity
and profile fields, or production AHCI attachment. Original Link driver bind,
disk/GPT discovery and root mount remain unproven.

Validation: focused test passed; full native Windows suite completed with exit
0 and the final success marker in `logs/native-suite-ahci-status.log`, with
status in the adjacent `.exit` file. The suite wrapper was confirmed terminal.
