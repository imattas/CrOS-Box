# SPI flash implementation status

The original installer's last run failed because flashrom could not find a
chipset and read active AP firmware. An optional **read-only** SPI attachment now
lets the unchanged guest flashrom automatically probe and read the full AP image.
The installer has not been retried with this attachment; writable firmware state
and actual update support remain incomplete.

## Native read-only attachment

`--flash-readonly images/gumboz-stock-ap.bin` snapshots exactly 16 MiB from a
read-only host file. Its experimental PCI profile exposes AMD LPC 1022:790e
(revision 0x51) and SMBus 1022:790b (revision 0x59) at 00:14.3 and 00:14.0.
These revisions select the compatible SPI100 path; they are not established as
the exact revisions in physical Gumboz hardware. Controller MMIO is at fec10000,
with the AP ROM mapped read-only at ff000000. Watchdog and SMBus decode remain
disabled, including after guest attempts to enable them. This is not complete
FCH or power-management emulation.

The attachment supplies JEDEC EF:40:18, recognized by the original flashrom as
Winbond W25Q128.V, and reports full-array status-register protection. This is a
deliberately selected compatible virtual part identity, not identification of
the actual physical board's flash chip. Protection cannot be disabled in this
mode; the NOR core has no persistence callback and guest ROM writes cannot alter
the copied flash buffer or source file. Writable flash state is not implemented.

`python vmm/tests/test_flash_guest.py` runs the unchanged binary with automatic
chip detection (`flashrom -p internal -r /tmp/ap.bin`), without `-c` or forced
programmer acceptance. It proves the guest-read SHA-256 equals
`84af3e24d8220155ff398c5227f5fea9f934060f314df8c8210b5574fa5186ec`, verifies
`--wp-disable` fails, and checks the preserved AP file is unchanged. The driver
uses SPI commands for discovery/status and the direct ROM mapping for bulk
reads; this does not prove full-image data transport through the SPI FIFO.
Logs are in `logs/nvram-flash-read.log`. A separate test rejects wrong-sized
flash files without modifying them.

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
This does not establish that a physical Gumboz has that particular part. The
Windows read-only attachment supplies the limited identity/protection interface
above; full status-register, SFDP and writable-part behavior still need work.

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
loss behavior are not emulated. The standalone NOR core lacks identification;
the Windows attachment supplies JEDEC/status reads as described above.
Protection/status writes, SFDP, reset/deep powerdown, suspended operations,
and security registers remain unsupported. The
caller owns the fixed-size backing buffer. No persistent host file backend is
included yet, and no firmware updater success or flash durability is claimed.

## Validation and next work

`powershell -File vmm/build-windows.ps1` runs `test_amd_spi.c` and `test_spi_nor.c`
alongside existing C tests. Coverage includes transfer-buffer boundaries,
missing/failed backends, write-enable consumption, page wrapping, bit programming,
sector erasure, read wrapping, and an end-to-end MMIO program/read transaction
through both cores. These tests do not execute flashrom.

Next: complete a compatible NOR part's writable protection contract; add an exclusively
opened, validated persistent flash file copied from the preserved Gumboz AP
component, then require original guest flashrom write/erase/protection changes
to persist across VM launches. Discovery and matching readback have passed for
the experimental read-only profile. Only after write-state checks should the
installer be retried. Preserve original
firmware package components and keep all updater writes confined to VM state.
