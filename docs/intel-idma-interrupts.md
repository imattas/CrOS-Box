# Intel GSPI IDMA interrupt bank

## Design and evidence

The original Hatch kernel's LPSS controller exposes an IDMA child, so a working
GSPI/Cr50 path needs a DMA controller as well as SPI framing. The chip-select
capability gap in `helios-gspi-contract.md` does not prevent implementing the
documented IDMA interrupt state machine. This component is separate from the
SPI endpoint, board identity, PCI routing and future DMA execution engine.

Intel document 615146 revision 1.2, **Generic SPI (GSPI) DMA Controller**,
documents two channel bits, five event classes, raw status, masked status,
per-channel mask write-enable bits, write-one acknowledgement, and combined
status. The pinned Hatch kernel revision `a4b7ca125cbd`, `drivers/dma/idma64.h`
and `idma64.c`, establishes the actual offsets and consumer path. Snapshots and
URLs are recorded in `intel-idma-interrupt-evidence.json`. The register database
has repeated titles with different URL suffixes: source URLs were selected
from the GSPI navigation section, not guessed from UART or I2C suffixes.

## Implemented scope

`intel_idma_irq` implements these register fields, relative to the IDMA child
(BAR0+0x800 in the LPSS layout):

| Relative offset | Behavior |
| --- | --- |
| 0x2c0 + 8*n | Read pending channel bits before masking |
| 0x2e8 + 8*n | Read pending bits AND enabled-mask bits |
| 0x310 + 8*n | Read mask bits; write bits 1:0 only where bits 9:8 enable writes |
| 0x338 + 8*n | Write one to clear the corresponding pending bit; zero preserves it |
| 0x360 | One summary bit per event class with unmasked pending work |

Here n=0..4 denotes transfer, block, source transaction, destination transaction
and error. The two channel bits are 0 and 1. A set mask bit enables delivery.
Masking preserves pending events; unmasking can assert the output immediately.
Acknowledgement updates raw, masked and summary views together. Multiple events
of the same pending class/channel coalesce into its bit. Other channels/classes
remain pending when one is acknowledged. No separate fabricated rearm command
is necessary.

A callback publishes changes in the combined logical interrupt level. It is
not an IOAPIC, MSI or physical pin polarity implementation. Initialization starts
a new object with raw and masks clear. Reset clears those arrays and deasserts
an existing output while retaining its callback. This does not connect the reset
to any unimplemented LPSS power/reset domain or assume that disabling the DMA
engine clears its interrupt status.

Only 32-bit low-register accesses are supported. High words, other widths,
unknown offsets, writes with reserved bits, writes to read-only registers, and
reads of acknowledgement registers return false without state mutation. Reads
return only implemented fields with other bits zero; this is a bounded model,
not evidence for every physical reserved-bit value. The integration layer must
preserve unsupported results instead of converting them to successful accesses.

`intel_idma_irq_latch` is an internal event input. It does not execute a transfer,
read guest memory, complete descriptors or clear channel-enable bits. A future
DMA engine must qualify and generate real events, including descriptor controls
and errors, before calling it. The unit tests inject synthetic events explicitly;
no production caller currently generates them. Channel-enable accesses still
fail. Thus enabling a channel cannot manufacture a completion interrupt.

## Validation and remaining work

The focused native test first failed because the new API did not exist, then
passed after implementation. It covers all five classes, all 16 combinations
of two-channel raw and mask bitmaps, write-enable behavior, retention while masked,
acknowledgement, repeated events, shared level aggregation, reassertion, reset,
unsupported registers/widths/values and failure atomicity. It is included in
`scripts/build-windows.ps1`, which the full Windows suite invokes.

No original ChromeOS driver has exercised this bank. It is not wired into PCI
or the WHP interrupt controller. DMA data movement, descriptor traversal,
channel lifecycle, peripheral handshakes, SSP FIFO behavior and actual interrupt
routing remain unimplemented. The next useful step is a real IDMA transfer engine
using the pinned driver's descriptors and matching register definitions, tested
with bounded memory and an SPI FIFO peripheral. That engine must feed this bank
only after actual work/errors, followed by original-driver integration once the
GSPI capability and board contracts are established.

The i915/graphical-login milestone remains unachieved. STRAP0 and ASF01 behavior
is unchanged.

Validation completed: `logs/native-suite-intel-idma-irq.log` ends with the full
native Windows success message; the process returned 0 and the matching `.exit`
file contains 0. The new component test ran in that suite. Fresh
`cros-box-installed-tpm.log` and `fresh-20261117-regression-boot.log` both contain
`localhost login:`. Existing STRAP0/ASF01 stop checks, persistent TPM/SPI engine
checks and original-kernel integration tests passed. This protects the Gumboz
baseline; it does not establish original-driver use of the new IDMA bank.

The next-step [transfer contract and original-source descriptor probe](intel-idma-transfer-contract.md)
establish byte-count, progress, linked-list and terminal interrupt requirements
for the DMA executor that will eventually feed this bank.
