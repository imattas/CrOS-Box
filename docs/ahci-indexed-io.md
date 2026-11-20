# AHCI indexed I/O window

`ahci_pci_bind_io_window` adds an optional non-IDE LBAR at PCI offset 20h.
It allocates 32 bytes in 16-bit I/O space and makes command.IOSE writable.
Without the binding, IOSE retains its previous read-only-zero behavior.
The owning bus must handle resource collisions and route guest I/O to the
new PCI adapter methods; production Windows attachment is still absent.

The contract is Intel 326776-003 sections 14.1.15, 14.1.39 and 14.2.4–14.2.5
(PDF pages 577, 591 and 601). Extracts are preserved in
`downloads/intel-ahci-indexed-io-source.txt`. SATACR1's documented value 48h
points to this index/data pair at LBAR+10h; publishing that capability before
providing the referenced interface would describe an incomplete device.
This change implements the DWORD path but does not yet expose the capability
chain or a complete Intel identity.

AIR at LBAR+10h starts at zero and stores bits 10:2. AIDR at LBAR+14h reads or
writes the selected register in the same HBA used by BAR5 MMIO. It is not a
separate data register with invented reset contents. Register writes share
one implementation path with MMIO, including MSI/mode preconditions and
pending-interrupt restrictions. IOSE gates I/O decoding independently of MSE;
bus mastering continues to gate DMA. D3hot suppresses both access paths.

LBAR supports aligned byte, word and DWORD configuration accesses, BAR sizing,
and relocation; reserved bits read zero and the I/O resource indicator reads
one. Its address is aligned to 32 bytes. Port range calculations do not wrap
at the end of the 16-bit I/O address space. Unsupported indexed AHCI registers
remain explicit stops. Legacy bus-master IDE registers and byte/word I/O
accesses are not implemented. Narrow data accesses need proper byte-enable
semantics; a read/modify/write substitute could corrupt W1C registers.

`test_ahci_io.c` checks sizing, relocation, IOSE/MSE independence, address
boundaries, index masking, shared MMIO/I/O register state, MSI mode guards,
power gating and index retention across D3hot. It failed against the missing
API before implementation, then passed. These are component results, not
original Link driver discovery or a normal boot.

Read-only code review found no actionable defects. The full Windows suite
completed with exit 0 and its final success marker in
`logs/native-suite-ahci-io.log`, with the adjacent `.exit` recording completion.
The current reproducibility manifest hashes the test, executable, source extract
and validation log.
