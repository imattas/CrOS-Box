# I2C, GPIO, and Cr50 boundaries

The virtual bus controller and security device must remain separate. The user
explicitly requires normal DesignWare bus behavior without Cr50-specific
registers, response data, or security state embedded in the controller.

| Component | Responsibility | Current state |
| --- | --- | --- |
| `dw_i2c.c` | Controller registers, RX buffering, START/repeated START/STOP, byte transfers, NACKs, interrupt masks | Original kernel driver binds and transfers bytes through board callbacks |
| `amd_gpio.c` | Input state, edge/level event capture, per-pin status and interrupt delivery | Original kernel driver binds; input/interrupt subset implemented |
| `legacy.c` | PIC arbitration, cascade, acknowledgment, EOI and ELCR trigger modes | Native tests and guest integration |
| `cr50.c`, `cr50_i2c.c` | Slave register selection, locality, status, burst/FIFO transport, readiness signaling | Standalone tests pass; original guest driver discovers identity and receives readiness interrupts |
| `tpm_engine.c`, reference core | TPM commands, authorization, startup/reset/clearing | Real commands, ownership persistence/clear tests, original userspace communication |
| `tpm_store.c` | Exclusive host storage, checksum validation, durable commits, Windows entropy | Native failure/persistence tests; no atomic power-loss recovery or host-resistant security |

DesignWare exposes byte-event callbacks with an address and START/read/write/
STOP/abort events. The Windows platform routes slave address 0x50
to a separate Cr50 instance. Cr50 signals readiness through a pin callback
connected to GPIO 3. Neither controller needs to know what a TPM command means.
An absent slave NACKs. No success response or TPM state is synthesized
by the bus or interrupt models. See [Cr50 transport scope](cr50-transport.md)
for the separate device layers and their limitations.

For the separate command engine, Microsoft's TPM reference source has been
fetched for evaluation at commit `ee21db0a941decd3cac67925ea3310873af60ab3` in
`downloads/ms-tpm-20-ref`. It is statically linked into the VMM, with custom
Windows entropy and persistent NV hooks replacing simulator defaults. Attaching
a state file is explicit. See [engine build evidence](tpm-engine-build.md) and
[state/lifecycle evidence](tpm-state.md).

## GPIO subset and sources

The board profile exposes `AMD0030`, UID 0, MMIO `0xfed81500` length `0x400`,
IRQ 7 level/low. These resources come from coreboot `e6103af7ae`:
[Picasso ACPI](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/picasso/acpi/sb_fch.asl),
[GPIO definitions](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/include/amdblocks/gpio_defs.h),
and [Picasso GPIO limits](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/picasso/include/soc/gpio.h).
The original kernel's
[pinctrl-amd driver](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/pinctrl/pinctrl-amd.c)
defines the accesses exercised by the guest.

The model supports input status, rising/falling/both-edge capture, high/low
level capture, independent status-enable/delivery-enable bits, write-one-to-clear
interrupt status, the master delivery gate, and grouped status registers. The
master gate starts enabled to represent the current direct-loader handoff.
GPIO 3 starts high; no readiness event is generated until a device drives it.
GPIO 63's register offset is the master control register, not an input pin.

This does not model electrical output behavior, pin muxing, debounce delays,
MaskStsEn timing, wake/suspend transitions, or the physical bonding of every
register slot. Wake-control fields are retained, but no wake event is invented.
The EOI command is not retained as a readable set bit. Persistent active level
sources remain deliverable through the parent PIC after acknowledgment.

ELCR ports `0x4d0/0x4d1` select PIC level inputs. Reserved edge-only IRQs
0/1/2/8/13 follow the masks used by the guest's
[i8259 driver](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/arch/x86/kernel/i8259.c).
Tests cover held levels through EOI on both PICs, deassertion, masking, GPIO
edge and level events, write-one-to-clear status, and summary grouping. Driver
binding alone is not evidence of an end-to-end Cr50 readiness interrupt.
The guest discovery regression additionally checks the original driver's Cr50
identity report and a nonzero GPIO 3 interrupt count.
