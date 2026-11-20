# Helios TPM transport investigation

The original Hatch root/init diagnostic reaches `TPM not available`. The current
Gumboz ACPI model exposes Cr50 through DesignWare I2C and AMD GPIO; the original
Hatch recovery kernel enumerates that I2C child but leaves its probe deferred.
Adding an Intel name to the AMD GPIO device would not implement Helios.

## Source evidence

[The source manifest](helios-tpm-source-evidence.json) records URLs and SHA-256
hashes. The public `firmware-hatch-12672.B` branch was resolved to immutable
coreboot commit `f9e2befdbe719d212ef5d174ea2bcdcd01370dad`. This is relevant branch
evidence, **not proof that it reproduces the extracted 12672.28.0 AP binary**.
The kernel sources are pinned to the original kernel revision `a4b7ca125cbd`.

The baseboard device tree places `google,cr50` on GSPI0 at PCI 00:1e.2,
chip select 0, exposed through `ACPI_DT_NAMESPACE_HID`. Its interrupt resource
is `ACPI_IRQ_EDGE_LOW(GPP_C21_IRQ)`, with GPP_C21_IRQ defined as 0x5d.
Helios configures GSPI0 for early initialization at 1 MHz and PCI mode.
Kconfig's TPM interrupt value 53 refers to GPE0_DW1_21; it must not be substituted
for IRQ 0x5d. The public source also disables GPIO community dynamic clock gating
because short pulses, particularly Cr50 IRQ pulses, could otherwise be missed.

The original installed kernel enables LPSS, its PCI frontend, PXA2xx SPI and
Cr50 SPI. The LPSS PCI source supports several controller IDs; their presence
does not establish which ID or reset state belongs to this particular Helios.

## Transport contract established by the original driver

- Each transfer uses a four-byte header: read bit 7 plus length minus one,
  byte 0xd4, then the high and low address bytes. Payload chunks are at most
  64 bytes, and chip select spans header, readiness polling and payload.
- Cr50 readiness is checked in a separate one-byte transfer after the header.
  The Cr50-specific driver deliberately does not accept readiness during the
  header. Readiness must correspond to actual device state.
- After inactivity the driver asserts chip select without payload for 1 ms,
  then waits for wake-up. Empty transfers therefore cannot simply be rejected
  as malformed commands by a future controller/transport integration.
- The ready IRQ completes an inter-transaction wait. It is not a TPM-command
  success response. The driver confirms observed IRQs before relying on them
  and otherwise falls back to its own documented delays.
- The driver requests `IRQF_TRIGGER_RISING`, while the public board resource
  describes edge-low. The ACPI/IRQ polarity path needs explicit investigation;
  neither description alone justifies choosing an arbitrary virtual edge.
- Probe accesses a streaming firmware-version register at 0x0f90: a write
  resets the string cursor, followed by four-byte reads. The existing I2C
  register-selector model does not supply this SPI contract.

## Implementation dependencies and next work

Keep the TPM command backend, Cr50 SPI device, Intel GSPI controller, and
interrupt routing separate. Reuse the existing persistent command engine only
where its behavior matches the SPI-facing TIS register contract. Do not translate
all SPI register offsets mechanically into the four I2C selectors.

Next, inspect original TIS core accesses and the matching Cr50 firmware's SPI
implementation, then implement a bounded SPI transport against those sources.
Tests must cover header decoding, actual FIFO effects, readiness, partial and
aborted transfers, wake behavior, and unsupported addresses. Integrating it
requires a documented LPSS controller identity and register model plus ACPI and
interrupt routing. This is implementation work remaining, not proof of an
evidence-blocked project.

No runtime device was changed or guest probe rerun for this source investigation.
Source downloads and hashes were checked; no full Windows regression run was
performed. No new TPM initialization, i915 device, DRM node or graphical login
is claimed. Existing Gumboz I2C behavior and unsupported hardware stops remain
unchanged.
