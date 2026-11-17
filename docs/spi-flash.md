# SPI flash implementation status

The original installer currently fails because flashrom cannot find a chipset
and read active AP firmware. The SPI100 controller and NOR storage cores are now
implemented and unit-tested, but are **not yet attached to the Windows guest**.
They do not change that installer result yet.

## Sources and selected scope

Gumboz's bundled AP firmware identifies coreboot revision `e6103af7ae`.
Its [Gumboz devicetree](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/mainboard/google/zork/variants/gumboz/overridetree.cb)
uses `soc/amd/picasso`. That revision's
[FCH SPI controller](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/spi/fch_spi_ctrl.c)
and [SPI definitions](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/include/amdblocks/spi.h)
define the SPI100 command registers and 71-byte transfer capacity. The
[ChromeOS flashrom driver](https://chromium.googlesource.com/chromiumos/third_party/flashrom/+/HEAD/sb600spi.c)
uses that register interface and discovers the controller via AMD LPC/SMBus PCI
devices. The exact board-specific PCI revision remains to be established before
claiming a faithful PCI identity.

The NOR core implements common 24-bit-address SPI operations on a 16 MiB backing
buffer, matching the AP firmware component's size. Instruction semantics are
consistent with the [Winbond W25Q128FV datasheet](https://media.digikey.com/pdf/data%20sheets/winbond%20pdfs/w25q128fv_rev_jun_2013.pdf).
This does not establish that a physical Gumboz has that particular part. No JEDEC
ID is currently advertised; a complete compatible part model must be selected
and its identification/protection/SFDP behavior implemented before guest probing.

## Implemented behavior

- SPI100 opcode, trigger, transfer lengths, and transfer buffer; busy state in
  both control and status registers; failed transfers preserve receive data and
  report IllegalAccess. Invalid MMIO widths/ranges and oversized transfers fail.
- NOR read/fast-read, write-enable/disable, and status read.
- Page programming requires write-enable, changes only 1 bits to 0, and wraps
  within a 256-byte page. This core accepts at most 256 data bytes per program;
  the controller's 71-byte limit is smaller.
- 4 KiB, 32 KiB, 64 KiB and whole-chip erase commands, with write-enable consumed
  only after successful completion.
- Mutations call a synchronous persistence callback before changing the visible
  backing buffer. No callback means read-only. A failed callback latches a fault
  and rejects all later commands; the VM integration must stop and reload storage
  rather than assume an unsuccessful file write changed nothing.

Operations complete synchronously; real chip programming/erase delays and power
loss behavior are not emulated. Protection/status writes, ID/SFDP, reset/deep
powerdown, suspended operations, and security registers are unsupported. The
caller owns the fixed-size backing buffer. No persistent host file backend is
included yet, and no firmware updater success or flash durability is claimed.

## Validation and next work

`powershell -File vmm/build-windows.ps1` runs `test_amd_spi.c` and `test_spi_nor.c`
alongside existing C tests. Coverage includes transfer-buffer boundaries,
missing/failed backends, write-enable consumption, page wrapping, bit programming,
sector erasure, read wrapping, and an end-to-end MMIO program/read transaction
through both cores. These tests do not execute flashrom.

Next: complete a compatible NOR part's ID/protection contract; add an exclusively
opened, validated persistent flash file copied from the preserved Gumboz AP
component; add board PCI discovery, controller MMIO and read-only flash mapping;
then require the original guest flashrom to probe and read it with matching
bytes. Only after those checks should the installer be retried. Preserve original
firmware package components and keep all updater writes confined to VM state.
