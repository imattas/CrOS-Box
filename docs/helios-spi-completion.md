# Helios SPI completion and FIFO evidence boundary

This is source-level execution evidence, not a new device capability or an
original ChromeOS guest integration result. The original i915 target still
requires coherent platform devices, including its Cr50 SPI controller.

## Reproducible completion contract

Run `.venv-tools/Scripts/python.exe vmm/tools/trace_hatch_spi_completion.py`.
The tool checks SHA-256 pins before extracting and compiling the unchanged
`pxa2xx_spi_dma_transfer_complete` and `pxa2xx_spi_dma_callback` functions from
Hatch kernel revision `a4b7ca125cbd`. Register constants also come from the
pinned original header. Clang compiles the functions in a temporary directory;
Linux service calls, MMIO, containing types and the atomic decrement are host
fixtures. No guest image is modified. Source URLs, hashes and event traces are
recorded in [the evidence manifest](helios-spi-completion-evidence.json).

The original `pxa2xx_spi_dma_prepare` assigns its completion callback to the
**RX descriptor only**, submits RX before TX, and starts both channels. This
assignment is source inspection evidence; the new probe executes the callback
and completion functions, not descriptor submission or the kernel scheduler.

The six probe scenarios verify exact service-call ordering:

1. RX callback without overrun clears DMA service bits, acknowledges the
   driver's status mask, writes SSTO zero and finalizes the transfer.
2. RX callback with ROR rechecks the status, performs the same cleanup, disables
   SSP, sets message status to `-EIO`, then finalizes.
3. Explicit error completion skips the redundant status read and takes the
   error cleanup path.
4. Error completion followed by an RX callback finalizes only once.
5. RX callback observing ROR followed by error completion finalizes only once.
6. Timeout, FIFO service and transmit-underrun status bits without ROR do not
   trigger this callback's error branch. This is a narrow driver observation,
   not permission to ignore those events in the controller.

The duplicate cases exercise serial orderings. They do not establish concurrent
kernel behavior: the atomic operation is a sequential fixture. The model must
not infer that TX DMA completion means bytes have reached the SPI endpoint.
RX completion requires actual receive data movement. Likewise, issuing a status
clear call is not evidence that a physical interrupt has deasserted.

## FIFO semantics still need reconciliation

Intel's matching Comet Lake-U register database, document 615146 revision 1.2,
documents six-bit level fields in
[SITF](https://edc.intel.com/content/www/us/en/design/products-and-solutions/processors-and-chipsets/comet-lake-u/intel-400-series-chipset-on-package-platform-controller-hub-register-database/1.2/spi-transmit-fifo-sitf-offset-44/)
and
[SIRF](https://edc.intel.com/content/www/us/en/design/products-and-solutions/processors-and-chipsets/comet-lake-u/intel-400-series-chipset-on-package-platform-controller-hub-register-database/1.2/spi-receive-fifo-sirf-offset-48/).
Watermarks encode thresholds 1 through 64. That does not explain how a full
64-entry FIFO is represented in the six-bit level field, or establish the
complete DMA request hysteresis and trailing-byte behavior.

There is another concrete mismatch to resolve before implementing PIO:
`pxa2xx_spi_txfifo_full` takes its default path for CNL, testing SSSR bits 11:8
against `SSSR_TFL_MASK`. The matching
[SSSR table](https://edc.intel.com/content/www/us/en/design/products-and-solutions/processors-and-chipsets/comet-lake-u/intel-400-series-chipset-on-package-platform-controller-hub-register-database/1.2/ssp-gspi-status-register-sssr-offset-8/)
labels those bits reserved. Do not copy older PXA FIFO fields into the CNL
controller simply because the generic driver contains that test. The pinned
PIO writers use this helper and the end-of-buffer condition without a TNF
check; there is no `SSSR_TNF` reference in this driver source. Returning zero
for these reserved bits would therefore not reproduce a full-FIFO indication
through this helper. Driver source alone cannot establish reserved-bit values.

The SSDR table's field access label is RO while its prose describes writes and
both original kernel and coreboot issue writes. This is an additional table
inconsistency, not evidence that writes should be silently discarded.

## Validation and next action

All six scenarios passed, repeated output was identical, and deliberate hash
mismatches for each input were rejected. No virtual-device implementation
changed, so the Windows suite and guest boots were not repeated. The previous
full passing suite remains `logs/native-suite-intel-idma-registers-final.log`;
this source probe does not strengthen its guest-integration claims.

Next, reconcile the CNL FIFO/status and DMA-request contracts using matching
published evidence before attaching IDMA to SSP. The chip-select capability,
clock/CS timing, reset and IRQ-routing gaps in
[the GSPI audit](helios-gspi-contract.md) also remain. A fabricated complete
controller would hide these dependencies rather than advance original i915
or TPM initialization. STRAP0 and ASF01 behavior is unchanged.
