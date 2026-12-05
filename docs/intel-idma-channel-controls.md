# IDMA channel control evidence

The block and descriptor executors do not yet expose IDMA channel registers.
Before building that layer, this audit records the exact original driver's
write sequences and the hardware distinction between a disable request and
completed termination. No runtime device behavior changes in this audit.

## Original-source control probe

Run `python tools/trace_hatch_idma_controls.py` from the repository root.
The tool reuses the pinned source hashes from the descriptor probe, extracts
seven original `idma64.c` functions unchanged, and compiles them with their
register definitions. MMIO accesses, delays and containing Linux types are
explicit host fixtures. The 64-bit write shim splits low/high like the original
wrapper's `lo_hi_writeq`; it does not establish physical bus ordering.

The probe checks two channels with four scenarios each: already-empty pause
and resume, already-empty drain and disable, drain becoming empty on the second
poll, and drain never becoming empty. These fixtures exercise source branches;
their returned register values are not physical observations or an implemented
controller. Repeated identical reads are losslessly recorded as value/count
runs in `intel-idma-control-evidence.json`.

The observed original-source sequence is:

1. Global off writes DMA configuration 0, masks all five interrupt classes
   using both channel write-enable bits, and polls the global enable bit.
2. Channel init writes CFG_LO=3, CFG_HI=1, enables transfer/error interrupts
   for its channel, and writes global DMA enable 1.
3. Channel start writes SAR/DAR zero, CTL_HI=0x1ffff, CTL_LO=0x18000000,
   the first descriptor pointer, and the channel-enable write-enable command.
4. Deactivation reads CFG_LO, sets SUSPEND and optionally DRAIN, then polls
   FIFO_EMPTY with a one-microsecond delay before each poll, up to 100 polls.
5. The termination path then writes channel disable. The pause/resume path
   instead clears SUSPEND through another CFG_LO read/modify/write.

The control-prefix length written during start is a sentinel before descriptor
fetch, not permission to transfer 0x1ffff bytes from the initially zero SAR/DAR.
The model must load the descriptor before interpreting its actual transfer.

The driver copies the read-only FIFO_EMPTY bit back into CFG_LO during its
read/modify/write operations. The model must preserve the writable controls
and derive FIFO_EMPTY from actual data state, rather than treating the copied
bit as a request to erase buffered data. Rejecting this ordinary read/modify/write
solely because bit 9 is set would also reject the original driver sequence.

In the never-empty fixture, the original deactivation function performs exactly
100 delayed polls and returns without a success/failure value. The subsequent
channel-disable command is still issued. Therefore a driver's stop sequence
does not prove that the emulated data path became empty, nor that its transfer
completed. The controller must retain correct event qualification independently
of driver polling policy. No fake FIFO_EMPTY or successful completion is justified
by that timeout.

## Global disable is not immediate register assignment

Intel document 615146 revision 1.2,
[GSPI DMA configuration](https://edc.intel.com/content/www/us/en/design/products-and-solutions/processors-and-chipsets/comet-lake-u/intel-400-series-chipset-on-package-platform-controller-hub-register-database/1.2/dma-configuration-dmacfgreg-offset-b98_2/),
specifies that writing DMA_EN=0 while channels remain active leaves readback at
1 until hardware has terminated all channel activity. The documented reset
value is 0. The related channel-enable table clears channel enable bits when
global DMA enable is 0; a pending disable request must not be conflated with
that effective disabled state.

The source probe's global reads use an explicitly idle fixture and therefore
read back 0 immediately after global off. That fixture does **not** test active
termination behavior. Future tests must separately cover disable requested
while a peripheral is stalled and while bytes remain buffered.

## Next implementation requirements

The register layer needs at least effective-disabled, enabled and
disable-pending states, with the latter driven by actual channel termination.
Channel start must validate its mode and LLP before dispatching descriptor
reads. Progress must distinguish source reads from destination delivery.
Completion must come from the executor finishing the final block, never from
a software disable, timeout or unsupported operation.

FIFO_EMPTY must reflect real buffered bytes; SUSPEND/DRAIN must be connected
to documented source/destination behavior before acknowledging those controls.
Unresolved active-disable or partial-word drain behavior must remain an explicit
unsupported result rather than discarded data. Real completion/error sources
then feed the interrupt bank with the proper descriptor and channel enables.

Validation: all eight host source fixtures passed twice with identical output;
an invalid source snapshot was rejected before compilation. The existing Windows
suite was not rerun because this change adds an analysis tool and evidence only.
No original guest integration, TPM discovery, i915 initialization or desktop
progress is claimed.

The subsequent [register-model implementation](intel-idma-register-model.md)
connects normal descriptor starts and actual completion to the interrupt bank.
It now implements the documented global-disable pending state: while any channel
is active, DMA_CFG still reads enabled; the model allows existing work to finish
and clears the effective bit only after all channels terminate. New starts and
re-enable requests are rejected during that pending interval.

It also supports the pinned driver's channel-stop sequence only after SUSPEND
and an actually empty FIFO. That stops the active descriptor without creating
completion events. SUSPEND preserves buffered bytes; DRAIN with buffered data
and CH_EN clear before quiescence remain explicit stops. The driver source probe
shows that it issues CH_EN clear even after its 100-poll FIFO_EMPTY timeout, but
that sequence does not establish how the hardware handles undrained data. The
model therefore does not claim successful termination in that case.
