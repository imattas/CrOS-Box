# Cr50 discovery evidence and next implementation boundary

The unchanged recovery kernel registers the `cr50_i2c` driver, but the current
virtual ACPI namespace exposes no I2C controller or `GOOG0005` device. The TPM
class is empty. The installed original kernel reaches `/sbin/init` through its
original dm-verity root configuration, then startup reports TPM unavailable.
The immediate missing interface is therefore device discovery and transport;
there is no evidence yet of a working TPM command processor.

`vmm/tests/test_tpm_discovery.py` preserves the positive stock-driver check and
records ACPI/TPM inventories in `logs/nvram-tpm-discovery.log`. It deliberately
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
interrupt on GPIO 3. The exact generated controller ACPI resources and GPIO
controller behavior still need to be implemented before wiring the guest interface.
These resources must not be replaced by a generic PC TPM merely to get a node.

Further resource tracing confirms that
[Picasso sb_fch.asl](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/picasso/acpi/sb_fch.asl)
defines I2C3 as `AMDI0010`, UID 3, with a 4 KiB MMIO window and an edge/high
interrupt selected from the PIC/APIC route. The
[Zork routing table](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/mainboard/google/zork/mainboard.c)
assigns I2C3 IRQ 11 and GPIO IRQ 7 in both modes. The VM currently routes its
recovery NVMe controller to IRQ 11; that collision must be resolved when wiring
I2C3. Do not silently share incompatible interrupt trigger modes.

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

This core is not yet connected to guest MMIO or ACPI. Passing its tests does not
prove that the stock driver initializes. The register contract follows the
[exact kernel controller header](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/i2c/busses/i2c-designware-core.h)
and master driver. The selected FIFO depth and component version are compatible
model choices, not measured physical Gumboz values. Real bus timing, DMA, slave
mode, 10-bit addressing, and RX-full clock stretching are not implemented.

## Reboot failure found by regression testing

The first full suite after adding the standalone controller passed its eight C
test groups and recovery integrations, but the installed-boot check failed.
An immediate repeat reproduced it: ChromeOS mounted the verified root, started
original init, reported the missing TPM, unmounted STATE, and requested reboot;
WHP then returned unrecoverable exit `0x4` (RIP `0x10000` on the first run,
`0x4c29` on repeat). The controller core is not linked into the VMM executable,
and this change did not modify its runtime code. The earlier green installed
check therefore did not establish reliable reboot handling.

The first failure is preserved in `logs/cros-box-installed-reboot-failure.log`.
Tracing showed that the backend ignored the kernel's `0xfe` writes to reset
port `0x64`. The [diagnostic reset lifecycle](reset-lifecycle.md) now recreates
the virtual hardware and restarts the configured direct loader. The installed
test has been strengthened to require a second execution of original init;
the timeout and unhandled-exit checks remain in place. This repairs the observed
reset path without claiming firmware execution or successful TPM initialization.

## Required progression

1. Derive and implement the board's DesignWare I2C and GPIO/interrupt resources;
   test discovery and actual register transfers using the original driver.
2. Connect the Cr50 transport to a real Windows-native TPM 2.0 command engine
   with persistent state. Unsupported operations must fail explicitly.
3. Prove original userspace communication and installed startup progression.
4. Exercise ownership clearing across real emulator firmware/reset transitions,
   including persistent TPM state before and after. The existing NVRAM request
   test must continue to leave completion unset until clearing actually occurs.

Firmware-interface compatibility, executed Verified Boot signature checks, and
hardware-backed security remain separate claims. No TPM compatibility or
physical security-chip resistance is claimed by this discovery result.
