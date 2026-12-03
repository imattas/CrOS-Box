# SDHCI v3 PIO eMMC component

## Scope and evidence

This is a standalone, host-side SDHCI v3 register model with a caller-configured
MMC/eMMC card profile. The pinned implementation reference is Linux v6.6 at
commit [`ffc253263a1375a65fa6c9f62a893e9767fbebfa`](https://github.com/torvalds/linux/tree/ffc253263a1375a65fa6c9f62a893e9767fbebfa),
specifically [`sdhci.h`](https://github.com/torvalds/linux/blob/ffc253263a1375a65fa6c9f62a893e9767fbebfa/drivers/mmc/host/sdhci.h),
[`sdhci.c`](https://github.com/torvalds/linux/blob/ffc253263a1375a65fa6c9f62a893e9767fbebfa/drivers/mmc/host/sdhci.c),
[`mmc.c`](https://github.com/torvalds/linux/blob/ffc253263a1375a65fa6c9f62a893e9767fbebfa/drivers/mmc/core/mmc.c),
and [`mmc.h`](https://github.com/torvalds/linux/blob/ffc253263a1375a65fa6c9f62a893e9767fbebfa/include/linux/mmc/mmc.h).
Register offsets, command indices, and the interrupt-status/enable handling
follow that source. The controller contract is scoped to SD Host Controller
Simplified Specification 3.00 (2011-02-25); the SD Association's official
specification/archive index is <https://www.sdcard.org/downloads/pls/archives/>.
The model does not claim support for later SDHCI revisions or vendor quirks.

The repository's [all-board platform inventory](all-board-platform-inventory.md)
shows SDHCI/MMC host modules packaged in multiple ROOT-A images. That is static
package evidence only; it does not prove eMMC attachment or discovery by this
model on any board.

## Implemented contract

- SDHCI v3 register subset: host version/capabilities, card/power/clock state,
  command/response registers, block settings, present state, software reset,
  interrupt status, interrupt enables, and signal enables.
- MMC initialization subset: CMD0, CMD1, CMD2, CMD3, CMD7, CMD8 (EXT_CSD),
  CMD9, CMD12, CMD13, CMD16, and CMD23.
- Sector I/O subset: CMD17/18 reads and CMD24/25 writes, through PIO accesses
  of 1, 2, or 4 bytes to the data register. Each full 512-byte write updates the
  attached `disk_backend`; reads load bytes from that backend. Transfers are
  limited to 128 blocks and checked against media bounds before starting.
- Transfer-mode bits for DMA, automatic CMD12/CMD23, and reserved fields are
  rejected at the register write; the controller does not silently retain
  modes it does not execute.
- Interrupt status is write-one-to-clear. The IRQ callback is level-driven by
  the intersection of pending status, interrupt-enable, and signal-enable bits.
- Host software reset clears host registers and active transfers while leaving
  the card protocol state separate. Command/data reset clears only the
  corresponding interrupt causes and recomputes the error-summary bit from any
  remaining error details. CMD0 performs the card idle-state reset.
- Media absence, readonly writes, bad ranges, unsupported commands, DMA
  selection, unmapped registers, and invalid data-phase access are visible
  errors; unsupported operations do not receive success responses.

The profile data (CID, CSD, EXT_CSD, OCR and clock) is supplied by the caller.
No board-specific identity or capacity is inferred. CMD1 readiness is
deterministic from the supplied `ready_after_op_cond` count. The model advertises
PIO only and rejects DMA mode; it has no DMA engine, tuning, UHS, 1.8V signaling,
SD card protocol, hotplug, or power-loss durability model. The configured card
is an MMC/eMMC protocol device, not a complete physical eMMC controller/card
implementation.

## Focused validation

Run from the repository root in PowerShell:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror tests/test_sdhci_emmc.c devices/sdhci/sdhci_emmc.c devices/storage/disk_backend.c -o build/test-sdhci-emmc.exe
./build/test-sdhci-emmc.exe
```

The focused test covers card initialization, response registers, EXT_CSD PIO,
single/multiblock reads and writes with backend-byte verification, interrupt
masking/acknowledgement, host reset, absent and readonly media, unsupported
commands/registers, rejection of DMA and automatic-command modes, and partial
command/data reset with an unrelated pending error detail. The latter test
injects the detail bit to exercise summary recomputation; it does not implement
ADMA. This is component correctness
evidence only. The device is not wired into runtime PCI/MMIO, and no original
ChromeOS guest discovery, boot, or login has been demonstrated.

## Next engineering step

Before guest wiring, add a platform integration layer that supplies board-matched
eMMC identity/capacity and routes the SDHCI register window and IRQ. That work
must be driven by a selected board's public ACPI/PCI topology and the original
guest's actual MMC host driver path; this component alone does not establish
either contract.
