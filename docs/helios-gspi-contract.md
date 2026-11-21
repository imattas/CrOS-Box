# Helios GSPI integration contract audit

This is source/documentation evidence, not a device implementation or original
guest integration result. The existing Cr50 SPI endpoint is not yet attached to
an Intel controller. No new TPM discovery, i915 initialization or desktop is
demonstrated here.

## Controller discovery precedes the TPM transport

Hatch kernel revision `a4b7ca125cbd` uses the Intel LPSS PCI/MFD path. Its
`spi-pxa2xx.c` selects `LPSS_CNL_SSP` for both CNL-LP (including 0x9daa) and
CML-LP (including 0x02aa). This establishes driver layouts, not which PCI
identity/revision the exact Helios platform exposes.

The LPSS layout has the functional device at BAR0+0x000 (size 0x200), private
registers at +0x200 (size 0x100), and IDMA at +0x800 (size 0x800). The MFD
driver reads capabilities at +0x2fc before constructing the children. Type
bits 7:4 select SPI when equal to 2; bit 8 clear means IDMA is present. The
driver's reset writes are 7 to deassert function/IDMA reset and 0 to assert
reset. Those writes alone do not establish all hardware reset side effects.

The CNL SPI child uses SSP control +0x220, chip-select control +0x224,
capabilities +0x2fc and clock gating +0x238. Its RX threshold is 1, TX low
threshold 32 and TX high threshold 56. These are driver-selected thresholds,
not proof of FIFO capacity. DMA is enabled in platform data.

## New evidence: capabilities are only partially documented

Intel document 615146, revision 1.2, is the Comet Lake-U 400-series on-package
PCH register database. Its similarly named capability pages describe different
devices. The unsuffixed URL is UART, `_1` is I2C, and **`_2` is GSPI**:

[GSPI capabilities](https://edc.intel.com/content/www/us/en/design/products-and-solutions/processors-and-chipsets/comet-lake-u/intel-400-series-chipset-on-package-platform-controller-hub-register-database/1.2/capabilities-capablities-offset-2fc_2/).

The GSPI table documents bit 8 default 0 (DMA present), bits 7:4 default 2
(SPI), and bits 3:0 as the instance number (0 for SPI0, 1 for SPI1). It lists
bits 30:9 as reserved with no numeric default, and does not establish bit 31.
Consequently it does **not** establish a complete reset value of 0x20.

This matters immediately: the pinned driver masks bits 12:9 with 0x1e00,
shifts right by 9, and sets `num_chipselect = ffz(field)`. Supplying zero in
those bits yields zero chip selects. The same revision's `spi.c` rejects a
controller with zero chip selects with `-EINVAL`, before `device_add`.
Conversely, inventing set bits to make this probe pass would manufacture a
hardware response. The source establishes the consumer, not the physical
value of this field. This is a documentation gap, not evidence that the real
hardware or Google's driver is broken.

Do not set NO_IDMA merely to avoid implementing DMA; that conflicts with the
documented default. Do not copy UART/I2C capability values into GSPI.

## Chip select and clock gating

[Intel's CS-control table](https://edc.intel.com/content/www/us/en/design/products-and-solutions/processors-and-chipsets/comet-lake-u/intel-400-series-chipset-on-package-platform-controller-hub-register-database/1.2/spi-cs-control-spi-cs-control-offset-224/)
documents software selection in bit 0, manual pin state in bit 1, output
selection in bits 9:8 (0 or 1; 2 and 3 reserved), and CS0/CS1 polarity in bits
12/13. The documented field defaults set both polarity bits and clear the
other named fields. This is not an inferred value for all reserved bits.

The original driver switches outputs before assertion and delays two SSP
clock cycles. For CNL it also temporarily forces the clock-gating control's
low two bits to 3, then restores the previous value. Its comment explains
that changing CS alone under dynamic clock gating does not immediately move
the pin. This is necessary for transactions with delays or no data, including
the Cr50 wake interaction. A model that immediately calls the endpoint on
every CS-register write would omit this behavior.

## Next implementation work

The [SPI completion probe](helios-spi-completion.md) now executes the pinned
original callback/error paths and records RX-owned completion and duplicate
suppression. It also identifies FIFO/status documentation discrepancies that
must be reconciled before modeling the controller.

1. Establish the capability chip-select field from a matching published
   register definition or corroborated original firmware initialization. The
   driver computation is insufficient evidence for a reset constant.
2. Audit matching SSP FIFO/status/interrupt and IDMA definitions. Keep the
   generic controller, DMA engine and Cr50 endpoint independent. A complete
   controller needs actual FIFO movement, completion and routed interrupts.
3. Establish clock-gating/CS timing and reset effects before connecting the
   existing endpoint, then validate controller transactions against the pinned
   driver. Preserve explicit unsupported results for unimplemented modes.
4. Attach the controller with coherent PCI/ACPI identity and the separately
   evidenced TPM interrupt route. Only an original guest probe can establish
   successful integration.

Sources and downloaded-file hashes are in `helios-gspi-contract-evidence.json`.
This audit adds no runtime behavior. Existing suite results remain historical;
no unchanged Windows or original-guest test was rerun for this document change.

Subsequent implementation: [the IDMA interrupt bank](intel-idma-interrupts.md)
models documented pending, mask, acknowledgement and combined-level state
independently of the unresolved chip-select capability. It does not yet execute
DMA or attach the controller to the guest.
