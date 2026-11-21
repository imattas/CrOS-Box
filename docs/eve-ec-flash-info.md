# Original Eve EC flash geometry discovery

Original ChromeOS flashrom now completes FLASH_INFO version-2 discovery through
the emulated EC: a 16-byte reply reports the bank count, then a 24-byte reply
includes the bank descriptor. Its next unsupported request is GET_CHIP_INFO
(`0x0005`, version 0, no parameters). This does not complete flashrom identification,
firmware updating or installation. Original ectool HELLO remains successful.

## Implemented contract

The existing pinned Eve read-command model implements FLASH_INFO (`0x0010`)
versions 0, 1 and 2. GET_CMD_VERSIONS reports mask 7 for this command in both
query formats, matching both original command tables and executed query handlers.

The geometry is the original Eve firmware's single-region configuration:

| Property | Value |
| --- | --- |
| Flash capacity | 524288 bytes, matching the bound backing image |
| Minimum write size | 1 byte |
| Erase/protection sector size | 4096 bytes |
| Sector count | 128 |
| Region descriptors available | 1 |
| Transfer-size recommendation on this LPC transport | 240 bytes |
| Flags | 0 |

The ideal page size in the source is 256 bytes, but the original handler calculates
the transfer recommendation using its response capacity. At the existing LPC
capacity of 248 payload bytes, subtracting the 8-byte write header cannot fit one
256-byte page. Its minimum-write-aligned fallback yields 240. This implementation
is scoped to that transport; it does not assume the value applies to other packet
capacities or EC profiles.

Version 0 declares 16 reply bytes, version 1 declares 24. Version 2 declares 16
bytes when zero descriptors are requested, otherwise 24, clamping any nonzero
16-bit request count to the one available descriptor. Reserved request bytes are
ignored. Descriptor count/size/exponents and reserved bytes match the original
handler. Short requests that cannot supply the count stop without modifying the
reply. Unsupported command versions return the original invalid-version status.

The handler model preserves untouched reply backing bytes. Original version 0
also writes zero flags at offset 20, beyond its declared 16-byte reply, while
leaving offset 16 untouched; the native command-buffer comparison reproduces this.
The existing LPC framing publishes the declared reply length. These tests do not
establish new guest-visible writes outside that length.

Geometry is metadata, not evidence that programming or erase works. No mutation,
protection change, reset acknowledgement or firmware verification is implemented
by this change. Those requests remain explicit unsupported operations. The
geometry query itself has no persistent state to reset and performs no backing
read/write operation.

## Evidence and validation

The original member SHA-256 remains
`253fadd84c48be3e20cc2c8f2fddc9b70c1cbec4dcd596777f3ae0a3fd35a4eb`.
Both [RO flash source](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/flash.c)
and [RW flash source](https://chromium.googlesource.com/chromiumos/platform/ec/+/ba2088ed3d597dee2dbe53419fc769c885aa5b1a/common/flash.c)
define `flash_command_get_info`, including version selection, descriptor clamping,
flags and transfer-size calculation. The [pinned protocol definitions](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/include/ec_commands.h)
define the packed bank descriptor and versioned fields. Original executable
comparisons establish the compiled geometry rather than assuming source defaults.

- `test_ec_flash_info.c` checks every 16-bit descriptor count for all three
  supported versions, unsupported versions, short/invalid inputs, preserved
  reply bytes and continued rejection of erase/program commands. A backend
  callback aborts if the geometry query incorrectly touches flash storage.
- `test_ec_flash_info_original.py` executes the unmodified RO/RW Thumb handlers
  in 36 cases and compares all 248 reply backing bytes with the native model.
  Code is read-only, parameters remain unchanged, and no helper is stubbed.
- `test_ec_dispatch_original.py` now has 82 original dispatch/query comparisons,
  including both FLASH_INFO query formats for each firmware image.
- Existing original flash-read/HELLO/protocol tests pass, including 12288
  original command comparisons across RO and RW.
- `test_ec_userspace_original.py` requires original ectool success, original
  flashrom EC discovery, both version-2 geometry replies and the exact new chip-info
  stop. It checks unchanged original kernel, recovery image, AP ROM and EC image.

The userspace test is an instrumented shell boot of the verified original root,
not normal init or a full installer run. Expected host exit remains 1 at the
explicit unsupported request. Component comparisons and this original-tool
integration do not establish a completed firmware update or graphical login.
The full native Windows suite finished with exit 0 and its final success marker.
Both Gumboz serial-login logs contain original init, dm-verity, TPM-ready and
login markers. Eve console interaction passed, and STRAP0/ASF01 stop regressions
remain intact. Clang static analysis reported no diagnostics for the changed
command model. Commands, source/log hashes and original guest results are in
[the evidence manifest](eve-ec-flash-info-evidence.json).

## Next engineering dependency

Derive GET_CHIP_INFO vendor, device-name and revision behavior from the matching
NPCX implementation and original handler. Identify any chip-identification
register dependencies before supplying values. Then continue original flashrom
discovery toward protection, erase/program and lifecycle support. Normal-init
alternate-mode handling (`0x0117`), Chrome rendering, STRAP0, ASF01 and authentic
firmware handoff remain independent unfinished requirements.

The pinned [NPCX system implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/chip/npcx/system.c)
reads vendor ID at `0x400c1020`, device ID at `0x400c1022` and chip ROM revision
at `0x00007ffc`. These addresses are separate from the attached external firmware
image. Source string mappings alone do not establish which raw values the Eve
hardware provides. No substitute vendor, part or revision value is supplied here.

The [subsequent identity investigation](eve-ec-chip-identity.md) adds published
NPCX586G part evidence and original-handler read traces, but leaves the ROM
revision unresolved. It also demonstrates an independent original-ectool route
to FLASH_PROTECT discovery that does not require chip identification first.
