# Six-BAR configuration discovery

The original Link kernel's `pci_setup_device` in `drivers/pci/probe.c`
invokes `pci_read_bases` for six resources on a normal PCI header. The pinned
source revision is `4e8877d9fb53d62ccb8f1be73f3d11452f6fb495`; see the
existing Link PCI enumeration inventory. BAR4 and BAR5 alone did not provide
the configuration accesses needed for that probe.

Intel 326776-003 sections 14.1.11–14, PDF pages 575–576, define the four
legacy command/control BAR registers. The optional non-IDE capability binding
now exposes their configuration storage as well:

| BAR | Offset | Resource size | Writable address mask | Probe readback |
| --- | --- | --- | --- | --- |
| 0 | 10h | 8 I/O bytes | FFF8h | 0000FFF9h |
| 1 | 14h | 4 I/O bytes | FFFCh | 0000FFFDh |
| 2 | 18h | 8 I/O bytes | FFF8h | 0000FFF9h |
| 3 | 1Ch | 4 I/O bytes | FFFCh | 0000FFFDh |

Each register begins at the documented value 00000001h. Bit zero is fixed;
reserved high/alignment bits remain zero. Byte, aligned word and DWORD writes
update only the addressed lanes. AHCI controller reset retains these PCI
registers. Platform reset and function reset are separate unfinished work.

This is configuration storage only. It does not implement legacy ATA port
execution, enable IDE mode, or infer firmware-assigned resource addresses.
The enclosing bus owner remains responsible for address assignment and
collision handling. Binding the component still does not create a complete
Intel identity or attach AHCI to WHP.

`test_ahci_bar_discovery.c` probes and restores all six BARs, checks default
values, partial writes, alignment, reserved bits, invalid accesses and AHCI
reset-request/register-phase retention (not completed PHY recovery). Its BAR5 mask is derived from its explicitly selected 4 KiB
test aperture; it is not a claim about physical Link's ABAR size. The Windows
regression suite compiles and runs the test.

Source PDF SHA-256:
`558cbf7e82b9f5ae2dfd366ce9e26b1edb646bc93e3a102be4a6d3799e60fded`.
The local source and extract are `downloads/intel-326776-003.pdf` and
`downloads/intel-326776-003-sata-config.txt`.

Original Link controller discovery, disk/GPT reads and root mount remain
unproven. Its earlier HWCR CPU stop, unknown AF capability byte, remaining
PCI profile fields and runtime attachment are still unresolved.

Validation: focused test passed; full native Windows regression suite finished
with exit 0 and the final success marker in `logs/native-suite-ahci-bars.log`.
The adjacent `.exit` file records status; the wrapper was confirmed terminal.
