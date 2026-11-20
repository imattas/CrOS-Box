# IDMA transfer contract before execution

The GSPI DMA register definitions in Intel document 615146 revision 1.2 and
Hatch kernel `a4b7ca125cbd` establish the following requirements for the next
transfer-engine implementation. These extend the implemented interrupt bank;
they do not claim that DMA movement already works.

## Length, progress and completion

CTL_HI bits 16:0 contain a **byte count**, not an element count or count minus
one. When the channel is active, readback reports bytes for which source read
commands have been issued. It is not a destination-completion counter. When
disabled, readback returns the original programmed length. The engine therefore
needs distinct programmed length, read progress and destination completion
state; immediately publishing completion when source reads finish is incorrect.

CTL_HI bit 17 is DONE. With status writeback enabled, the hardware writes this
bit into the descriptor at block completion. Intel specifies that a descriptor
already marked DONE is not transferred; this is not permission to pretend it
completed successfully. Status writeback controls and that stopping behavior
must be modeled or explicitly rejected before execution.

The GSPI channel-enable definition says hardware clears enable after the last
destination transfer completes. Consequently neither descriptor fetch nor
read issuance alone is sufficient to clear enable or signal completion.

## Addressing and descriptor control

CTL_LO controls increment/fixed addressing independently at source bit 10 and
destination bit 8. Transfer type bits 21:20 select memory/memory,
memory/peripheral, peripheral/memory or peripheral/peripheral. Descriptor
chaining uses bits 28 and 27; interrupt generation is enabled by bit 0.
Unsupported transfer modes must fail before modifying guest state, rather than
being treated as a simple memory copy.

LLI fetches use 32-bit accesses; LLP low bits 1:0 are not stored. Intel warns
against a linked-list pointer whose lower 32 bits are zero at a 4 GB boundary.
The model must not truncate a high address, reinterpret an unsupported pointer,
or let unvalidated descriptor reads reach arbitrary host memory. The driver's
8-byte allocation alignment does not establish an 8-byte hardware requirement.

## Reproducible original-source descriptor probe

Run from the repository root:

```powershell
python vmm/tools/trace_hatch_idma_descriptors.py
```

The analysis tool hash-pins the original downloaded `idma64.c` and `.h`, extracts
`convert_burst`, `idma64_hw_desc_fill` and `idma64_desc_fill` unchanged, and
compiles them with clang in a temporary directory. It also uses the original
CTL macros and LLI/hardware-descriptor structure declarations. Host fixtures
replace Linux service types and containing structures; bit-scan helpers use
compiler intrinsics. This is host execution of original source functions, not
execution of the Google kernel binary, a physical trace or a guest modification.

Six synthetic chains, each containing two descriptors, cover both transfer
directions, 64-bit RAM and LLI addresses, an 8-bit peripheral, and first-block
lengths 64, 66 and 63. The second block is four bytes. Assertions independently
check the full CTL words, addresses, links, byte count, accumulated chain length,
and zero initial status fields. Static assertions verify the 40-byte LLI and
CTL/status offsets. The last descriptor alone has INT_EN set and chaining
disabled. The byte count is preserved when memory-side width changes between
four, two and one byte. Input bursts 2 and 4 become encodings 1 and 2.

Recorded output and register-document hashes are in
`intel-idma-transfer-evidence.json`. The probe passed twice with identical
output. A separate negative check replaced the source bytes with an invalid
snapshot through a host mock and confirmed rejection before compilation.

## Next implementation boundary

Implement real descriptor fetch and memory/peripheral transfers with bounded
guest-memory access, FIFO handshakes, separate read/write progress and channel
lifecycle. Preserve partial-transfer state on an actual failure; never raise
successful completion for a rejected or incomplete operation. Determine the
documented status-writeback and fault semantics before exposing those modes.
The existing interrupt bank accepts events; it cannot establish when the
transfer engine has legitimately generated them.

The GSPI capability-field gap, controller/PCI/ACPI/IRQ integration and i915
device model remain separate work. No new original-guest run or Windows device
regression was performed for this source-analysis tool; runtime device behavior
is unchanged from `6237f8c` and no new graphical functionality is claimed.

Subsequent component implementation: [block byte movement](intel-idma-block-datapath.md)
provides real single-beat memory/peripheral transfers and width conversion.
Linked descriptors, bursts, channel registers and event generation remain future
controller work; the block primitive does not claim to accept every descriptor
produced by this probe.
