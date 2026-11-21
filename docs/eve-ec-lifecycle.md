# Eve EC flash and LPC integration prerequisites

The protocol-3 packet component is implemented, but no EC is advertised to the
guest yet. This follow-up establishes original image layout and additional
runtime contracts needed for a truthful LPC/command backend. It does not claim
new original-driver discovery or successful installation.

## Original flash layout

`python vmm/tools/inspect_eve_ec.py downloads/eve-firmwareupdate` inventories
the pinned original updater without extracting or modifying firmware. Both
the package and embedded EC image SHA-256 are required to match. The EC image
contains FMAP **1.0** at `0x22000`, named `EC_FMAP`, with base `0x10088000` and
size `0x80000`. The existing AP inventory accepts FMAP 1.1 and is deliberately
unchanged; it must not be silently loosened for this different image.

| Region | Offset | Length | Meaning |
|---|---:|---:|---|
| `EC_RO` / `FR_MAIN` | `0x40` | `0x38000` | RO code following the 64-byte boot header |
| `WP_RO` | `0` | `0x40000` | Protected storage half |
| `EC_RW` | `0x40000` | `0x38000` | RW executable region |
| `RO_FRID` | `0x184` | `0x20` | `eve_v1.1.6585-859d2ea99` |
| `RW_FWID` | `0x40144` | `0x20` | `eve_v1.1.6659-ba2088ed3` |

The inspector reports every area and its hash, rejects invalid lengths,
duplicates, unsupported headers and unterminated names, and requires exactly one
valid map. Intentional region aliases/containment are valid; a blanket
non-overlap rule would reject the real image.

The matching [NPCX layout source](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/chip/npcx/config_flash_layout.h)
selects protected storage `[0, 0x40000)` and writable storage
`[0x40000, 0x80000)` for NPCX5M6G. The code executes from SRAM, while storage is
memory-mapped external SPI. The
[chip configuration](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/chip/npcx/config_chip.h)
specifies a 4 KiB erase/protection bank, one-byte minimum write, and 256-byte
ideal flash page. These do not imply that a 256-byte payload fits a 256-byte
host packet: headers and command parameters consume part of that packet.

## Command semantics that must remain distinct

The original [flash command implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/flash.c)
establishes several different outcomes:

- `FLASH_READ` rejects a response larger than the response capacity with the
  overflow result. A failed backing flash read produces the generic EC error,
  not fabricated data or a guessed invalid-parameter result.
- Write and erase check `ALL_NOW` protection and the currently executing image
  before attempting the actual flash operation. Successful command completion
  must follow real memory effects and persistence.
- Erase can enter an in-progress state. The LPC implementation suppresses an
  intermediate in-progress response and publishes completion when work ends.
  It is incorrect to clear busy solely because the host polls status.

The [active-image overlap check](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/system.c)
uses executable offsets and lengths. It is not equivalent to protecting the
entire RO/RW storage half. A backend needs explicit current-image and protection
state; merely loading an image file does not establish that its RO or RW code
has executed. Version strings likewise must not be presented as execution proof.

## LPC discovery details

The original kernel tries MEC addressing before direct LPC. The source shows
MEC address writes going into the same I/O range used as the NPCX packet window;
a correct direct-window model must tolerate ordinary window bytes without
pretending to implement a MEC controller. The fallback reads the EC ID from
the direct memory map.

Matching NPCX firmware initializes memory-map ID bytes `E`, `C`, ID version 1,
event-map version 1 and host-command flags. That does not justify returning
zeros for every other memory-map byte. Those bytes include real platform state.
LPC port state, command dispatch, memory-map state and flash persistence should
remain separate components. Exact sources are retained with the prior
[EC contract](eve-ec-contract.md).

The next implementation should connect bounded packet storage and status
transitions to a command backend using this image/layout evidence, then exercise
the original kernel's actual command sequence. Keep missing commands explicit.
Do not add `GOOG0004` merely to make discovery appear successful before those
transactions can be completed honestly.

## Validation

Three focused inventory tests passed, covering the original archive, malformed
map boundaries/duplicate names and rejection of an unrecognized package. The
three existing AP firmware-inventory tests also passed unchanged. The read-only
inspection succeeded against the pinned package. No guest or
device code changed and no VM was booted in this follow-up. The full native
suite was not rerun; its last result remains the passing run recorded at
`66a8981`. The inventory test is included in future full runs.

[The evidence manifest](eve-ec-lifecycle-evidence.json) records source hashes,
lookup failures, the original image map and the inspector result. No binary,
generated image or flash state is committed.
