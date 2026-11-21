# W25X40 flash-array and protection foundation

This change adds a separate W25X40CL-compatible array/protection core for future
EC flash integration. It is not connected to native EC host commands yet. Original
flashrom still stops at GET_CHIP_INFO; the separate original ectool protection
probe still stops at FLASH_PROTECT version discovery. No new original-guest
command completion, firmware update or installer success is claimed.

## Implemented scope

`w25x40.h` / `w25x40.c` model a 512 KiB caller-owned array with explicitly supplied
nonvolatile status and WP input. They do not infer the physical flash's initial
state from an EC image or reuse the AP's 16 MiB SPI NOR identity/state.

The core implements the documented TB/BP protection ranges, SRP/WP status-write
gating, WEL and BUSY state, staged single-byte nonvolatile status updates,
1..256-byte programming with page wrap, and 4 KiB/32 KiB/64 KiB/chip erase.
Program destinations must be erased: unsupported reprogramming is rejected before
state mutation. Protected regions remain readable. Bounds and unsupported inputs
return false rather than producing a successful transaction.

Accepted operations enter BUSY with a pending transaction. The explicit completion
call invokes a backing-store callback; only its successful result publishes new
array/status bytes and clears BUSY/WEL. The callback must persist the complete
transaction before returning true. A failed or partial backing commit latches a
fault and prevents further operations until the caller reloads storage into a new
context. The core does not pretend to roll back an external partial write.

An idle power-cycle clears WEL while retaining nonvolatile status and array bytes.
Power interruption during an operation is unsupported, as are WP changes while
busy. This is an explicit scope boundary, not a prediction of partially programmed
silicon. No cycle duration, bit-level SPI decoder, volatile-status-write mode,
power-down mode, electrical behavior, JEDEC identity or NPCX controller reset is
implemented. Caller buffers must be valid and must not alias the model structure.
Read output buffers must also be separate from the backing array; DMA validation
belongs to the future controller/front end, not this caller-owned array API.

## Evidence

The primary hardware reference is Winbond's W25X40CL datasheet, Revision E,
2012-10-15, [public PDF mirror](https://cdn.promelec.ru/upload/grab/datasheet.lcsc.com/lcsc/2410121501_Winbond-W25X40CLSNIG_C19617.pdf).
Relevant sections are 7.2.1, 8.1.1–8.1.7, 8.2.7 and 8.2.14–8.2.18.
The manufacturer's [documentation index](https://www.winbond.com/hq/support/documentation/?__locale=en&pno=W25X40CL)
currently lists a later revision; the implemented scope is tied to the reviewed
Revision E, not an uninspected revision. The PDF was readable through the browsing
tool; a separate local download timed out and is not claimed as a hashed artifact.

The [pinned Eve board configuration](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/board/eve/board.h)
selects `CONFIG_SPI_FLASH_W25X40`. This establishes the firmware's protection-layout
selection, not a measured part/revision on matching hardware.
The [pinned protection translator](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/spi_flash_reg.c)
recognizes only none, lower quarter and lower half for that configuration. The
array core supports the datasheet's additional hardware ranges; this does not mean
the original firmware translator accepts them.

The [NPCX flash implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/chip/npcx/flash.c)
separately maintains UMA locking and saved status values. Its old status-transfer
code reads a second register and issues a two-byte status write. The single-status
register datasheet does not by itself establish all observable behavior of those
transactions. No invented second register or successful controller transaction is
added here. Native integration must resolve that contract or establish a matching
supported flash-device profile with adequate evidence.

## Validation and limitations

`test_w25x40.c` tests all BP/TB/SRP combinations against literal protection ranges,
page wrap, protected reads, erased-destination enforcement, each erase size,
WEL/BUSY sequencing, WP/SRP gating, invalid ranges, reserved status-write bits,
missing persistence backends, idle reset and refused busy reset. It also reloads
status/array data from a real temporary file and injects a partial file write:
failure must leave modeled bytes unpublished and prevent successful completion.
This checks callback/file integration, not physical power-loss durability.

The native build script runs this regression. Static analysis of the new core
reported no diagnostics. The complete native Windows suite passed with exit 0,
including both original Gumboz installed-system serial-login paths, Eve's visible
console test, and the preserved STRAP0 and ASF01 stop tests. Full-suite results
and source hashes are recorded in the
[companion evidence manifest](eve-ec-flash-array-evidence.json).
These existing guest regressions do not exercise the new standalone core.
A preliminary suite run was intentionally cancelled
after the erased-destination scope was tightened; only the subsequent final-source
run can establish this patch's compatibility result.

## Next engineering dependency

Keep the SPI flash array and NPCX UMA controller separate. Establish controller
status-transaction behavior, implement its lock/saved-status/reset state, and derive
the EC response from those states plus the modeled WP input. Connect persistence
to a separate writable virtual EC backing rather than Google's source image.
Only then expose host-command mutations and verify original ectool read-back and
actual backing-byte enforcement. Chip identity, normal-init alternate mode,
graphics rendering and authentic firmware execution remain separate dependencies.
