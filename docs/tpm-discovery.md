# Cr50 discovery evidence and next implementation boundary

The unchanged recovery kernel registers the `cr50_i2c` driver and now binds its
original DesignWare driver to the virtual `AMDI0010` I2C3 controller. The
`GOOG0005` slave is attached at address 0x50 with GPIO 3 readiness signaling.
The driver reports `cr50 TPM 2.0 (i2c 0x50 irq 16 id 0x28)` and receives readiness
interrupts. With the explicit persistent engine attachment, the original kernel
initializes TPM 2.0 and exposes `/dev/tpm0`. Original `tpmc` getversion,
selftestfull, and getrandom commands succeed. Without an attachment, command
execution still fails explicitly. The installed original kernel reaches
`/sbin/init` through its original dm-verity root configuration, reports `TPM ready`,
starts normal services, and reaches the serial login prompt. The graphical UI
exits; no desktop is claimed. See [TPM state and limits](tpm-state.md).

`vmm/tests/test_tpm_discovery.py` preserves the positive stock Cr50-driver check,
requires the original DesignWare driver to bind and register an adapter, and
requires the Cr50 identity report and a nonzero GPIO 3 interrupt count, rejects
readiness timeouts or polling fallback, and records ACPI/TPM inventories in
`logs/nvram-tpm-discovery.log`. The attachment test observed 23 GPIO 3 interrupts
and 90 I2C controller interrupts; exact counts are not fixed assertions. It deliberately
does not require an empty TPM class, so future working hardware can pass it.
This is a recovery diagnostic with `rdinit=/bin/sh`, not a normal-boot test.
The separate installed-boot test exercises original init without that argument.

## Board-derived contract

The bundled Gumboz AP package identifies coreboot revision `e6103af7ae`.
Its [Zork Kconfig](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/mainboard/google/zork/Kconfig)
selects TPM I2C bus 3 and address `0x50`. Gumboz selects the Dalboz baseboard in
[Kconfig.name](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/mainboard/google/zork/Kconfig.name). The
[Dalboz baseboard device tree](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/mainboard/google/zork/variants/baseboard/devicetree_dalboz.cb)
places `GOOG0005` under controller MMIO `0xfedc5000`, with an edge-low
interrupt on GPIO 3. The virtual ACPI resources use these assignments, with
I2cSerialBus and GpioInt descriptors derived from the pinned coreboot TPM
driver and ACPI resource emitter. GPIO implements the required input/interrupt subset.
These resources must not be replaced by a generic PC TPM merely to get a node.

Further resource tracing confirms that
[Picasso sb_fch.asl](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/picasso/acpi/sb_fch.asl)
defines I2C3 as `AMDI0010`, UID 3, with a 4 KiB MMIO window and an edge/high
interrupt selected from the PIC/APIC route. The
[Zork routing table](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/mainboard/google/zork/mainboard.c)
assigns I2C3 IRQ 11 and GPIO IRQ 7 in both modes. The VM now reserves IRQ 11 for
I2C3 and routes its experimental NVMe devices to separate IRQs 6 and 13, the
board's PIC PIRQ A/B numbers. PCI interrupt-line fields, ACPI _PRT entries, and
host PIC callbacks agree, including after diagnostic reset. These are virtual
NVMe assignments, not a claim about physical Gumboz SSD routing.

The [ChromeOS 6.6 Cr50 driver](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/char/tpm/tpm_tis_i2c_cr50.c)
matches `GOOG0005` and expects Cr50 DID/VID `0x00281ae0`. Locality-relative I2C
registers are ACCESS `0`, STS `1`, FIFO `5`, DID_VID `6`, with locality shifted
left four bits. Status accesses use four bytes; the maximum burst is 63 bytes.
Reads use write-register, wait-ready, read-data transactions. The source was retrieved at the guest kernel revision `f1167629f209`; its
SHA-256 is `479d6304674d2d9c7741184a26526c031850d32cb41e8b2ec3909672af6eaa3f`.

## Controller core

`vmm/src/dw_i2c.c` implements a standalone synchronous master controller with
64-byte RX capacity, 7-bit slave addressing, repeated START, STOP, address/data
NACK distinction, abort flushing, interrupt masking/clearing, FIFO thresholds,
and disabled-only target configuration. Its byte-event backend is deliberately
independent of TPM commands. An absent backend NACKs rather than returning
invented bytes. Native tests cover these behaviors in `test_dw_i2c.c` and run
as part of the permanent Windows suite.

The core is connected to Windows guest MMIO and ACPI. The original recovery
kernel binds `i2c_designware` and registers a `Synopsys DesignWare I2C adapter`.
The Cr50 probe additionally exercises locality, identity reads and readiness
interrupts over this controller. The register contract follows the
[exact kernel controller header](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/i2c/busses/i2c-designware-core.h)
and master driver. The selected FIFO depth and component version are compatible
model choices, not measured physical Gumboz values. Real bus timing, DMA, slave
mode, 10-bit addressing, and RX-full clock stretching are not implemented.

ACPI timing packages follow the pinned coreboot DesignWare equations with
Gumboz's 150 MHz input clock, 98 ns rise, 17 ns fall, and default 300 ns hold.
For the model's selected zero spike-suppression count, SSCN is 687/791/45 and
FMCN is 125/227/45 (high/low/hold counts). Transactions are synchronous; these
values do not establish measured physical bus timing. AMDI0010 selects the
original driver's `ACCESS_INTR_MASK` workaround, which toggles the interrupt
mask to retrigger a pending condition on the edge-triggered IRQ route. A core
test preserves this behavior.

The board's `AMD0030` GPIO controller is now exposed at
`0xfed81500`, length `0x400`, IRQ 7. Cr50 uses GPIO 3, edge-low. Definitions are
in the pinned Picasso `gpio.h`, common `acpimmio_map.h`, and `sb_fch.asl`; the
exact guest kernel implements it in `drivers/pinctrl/pinctrl-amd.c`. The original
AMD driver binds, and input/interrupt semantics have native tests. Separate Cr50
register/slave layers are attached through Windows board callbacks. The separate
reference engine has optional persistent state attachment and tested commands.
Readiness exchange is observed in the original driver's probe. See
[device boundaries](device-boundaries.md) for the separate controller/device
responsibilities and incomplete GPIO features.

## Reboot failure found by regression testing

The first full suite after adding the standalone controller passed its eight C
test groups and recovery integrations, but the installed-boot check failed.
An immediate repeat reproduced it: ChromeOS mounted the verified root, started
original init, reported the missing TPM, unmounted STATE, and requested reboot;
WHP then returned unrecoverable exit `0x4` (RIP `0x10000` on the first run,
`0x4c29` on repeat). At that stage the controller core was not linked into the VMM executable,
and that change did not modify its runtime code. The earlier green installed
check therefore did not establish reliable reboot handling.

The first failure is preserved in `logs/cros-box-installed-reboot-failure.log`.
Tracing showed that the backend ignored the kernel's `0xfe` writes to reset
port `0x64`. The [diagnostic reset lifecycle](reset-lifecycle.md) now recreates
the virtual hardware and restarts the configured direct loader. The installed
test has been strengthened to require a second execution of original init;
the timeout and unhandled-exit checks remain in place. This repairs the observed
reset path without claiming firmware execution or successful TPM initialization.

## Required progression

1. Preserve the passing original-driver transport and GPIO readiness regression
   while extending device semantics.
2. Preserve real command, persistence, and original userspace regressions while
   implementing missing Cr50 vendor/security-controller behavior.
3. Diagnose services that block the desktop after installed startup progression.
4. Exercise ownership clearing across real emulator firmware/reset transitions,
   including persistent TPM state before and after. The existing NVRAM request
   test must continue to leave completion unset until clearing actually occurs.

Firmware-interface compatibility, executed Verified Boot signature checks, and
hardware-backed security remain separate claims. Limited command compatibility
is demonstrated; full Cr50 compatibility and physical security-chip resistance
are not established.
