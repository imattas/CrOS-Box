# IDMA block byte movement

`intel_idma_block` implements a bounded block data path needed by the future
Intel GSPI DMA controller. It is not attached to PCI or an original guest and
does not implement the complete IDMA engine. It moves actual bytes through
caller-supplied memory/peripheral callbacks; no successful callback response or
completion is synthesized for a failed operation.

## Supported contract

The implementation follows the CTL_LO/CTL_HI definitions and original-source
descriptor evidence in `intel-idma-transfer-contract.md`. Supported blocks use
memory-to-peripheral or peripheral-to-memory flow, incrementing memory, a fixed
peripheral address, 1/2/4-byte source and destination widths, single-beat bursts,
and a nonzero byte count up to 0x1ffff. It accepts either INT_EN value but does
not generate interrupts; event qualification belongs to the future controller.

Start rejects unsupported transfer types, chaining, gather/scatter, nonzero burst
encodings, DONE, priority/weight bits, invalid widths, zero length, partial-width
tails, misalignment and address overflow. It also rejects replacement of an
active block. Rejection leaves the existing object unchanged. This is an explicit
implementation boundary, not a claim that the physical device rejects all those
modes. The original driver can generate larger bursts and linked descriptors;
those requests are not yet executable by this primitive.

The pinned `spi-pxa2xx.c` initializes platform `dma_burst_size` to 1.
`spi-pxa2xx-dma.c` uses that value when no chip-specific override exists,
programs the peripheral address as the SSP base plus SSDR, and passes the
peripheral width and burst size to IDMA. `convert_burst` maps 1 to encoding 0.
Thus this supported mode corresponds to the driver's default branch, not an
invented transfer format. This source trace does not prove which overrides or
scatterlists an actual Helios guest will use; descriptor fetch and channel
integration are still needed even for a single-block request.

Each step performs at most one synchronous read or write beat. Little-endian
bytes are buffered to convert widths without truncating or duplicating data.
The four-byte staging buffer is an implementation detail, not a claimed physical
FIFO size. The model does not expose it through a FIFO-size register.

Callbacks return OK, WAIT or FAULT. WAIT/FAULT callbacks must not mutate memory
or consume peripheral data. WAIT leaves progress unchanged and is retried later.
A successful read increments read progress; a successful write increments
delivered progress. Completion occurs only after every byte is delivered. These
synchronous reads are also issued reads, but the primitive does not emulate
outstanding bus requests, clocks, burst timing or PCI posted-write behavior.

The memory backend must validate mapped ranges and access permissions; the
primitive never converts a guest address into a host pointer. It prevalidates
alignment, size and 64-bit span arithmetic. A memory fault is terminal, retaining
already delivered bytes, read/delivery counters and undelivered staging data.
No retry occurs after fault and no hardware error code/interrupt is fabricated.
Reset discards internal progress and staging without undoing prior writes or
peripheral reads; it is an explicit object reset, not an asserted PCI/LPSS reset
contract. Callback bindings are retained.

## Controller prerequisites

The future caller must establish the no-writeback/no-reload channel mode before
starting this primitive. Matching CFG_LO documentation defines CTL_HI writeback
at bit 5, source/destination status writeback at bits 7/6, source suspension at
bit 8, drain at bit 10, and reload at bits 30/31. CFG_HI assigns peripheral
handshake interfaces. These controls are not implemented by this block API and
must not be silently acknowledged by a wrapper.

Original `idma64_chan_init` selects burst-alignment bits in CFG_LO and source
interface 1/destination interface 0 in CFG_HI. These source expressions do not
by themselves establish the physical SSP request wiring. The new callback's
peripheral argument selects an abstract endpoint; no platform identity or
handshake routing has been invented.

## Tests and evidence category

`test_intel_idma_block.c` exercises all 18 direction/source-width/destination-width
combinations with actual 128-byte memory/FIFO contents and 64-bit memory
addresses. It checks stalled reads and writes, retained width-conversion bytes,
no replay after completion/fault, partial delivery before a destination fault,
peripheral consumption before a memory-write fault, backing-memory limits,
maximum byte count, invalid modes/lengths/addresses, missing callbacks, atomic
start rejection and reset behavior. The test initially failed because the API
did not exist and passed after implementation. It is now part of the native
build and full Windows regression suite.

This is component evidence with synthetic memory and FIFO endpoints. It does
not demonstrate actual GSPI DMA, original driver execution, TPM discovery, i915
initialization or a graphical desktop. Next work is descriptor fetching/chaining,
burst and channel-control behavior, followed by SSP FIFO integration and real
completion/error events into the existing interrupt bank. The capability-field
gap remains independent.

The additional CFG register source URLs/hashes are recorded in
`intel-idma-block-evidence.json`; existing CTL sources are in
`intel-idma-transfer-evidence.json`.

Validation completed: `logs/native-suite-intel-idma-block.log` ends with the
native Windows regression success message, the process exited 0, and the
matching `.exit` file contains 0. Both new IDMA tests ran. Fresh
`cros-box-installed-tpm.log` and `fresh-20261117-regression-boot.log` contain
`localhost login:`. Existing STRAP0/ASF01 stop, TPM persistence, firmware and
original-kernel integration regressions passed. These guest runs validate the
preserved baseline, not use of this unconnected datapath by Google's driver.

Subsequent [descriptor-fetch and chaining work](intel-idma-chained-transfers.md)
feeds this block primitive from memory-backed LLIs. Channel registers, lifecycle
and event qualification are still separate prerequisites for guest integration.
