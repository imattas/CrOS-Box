# Eve EC version-query contract

This investigation executes the original Eve RO and RW `GET_VERSION` handlers
to establish the next native-device implementation contract. It does not add a
native command response or remove the original-userspace `0x0002` stop described
in [the EC startup report](eve-ec-pd-startup.md).

Subsequent implementation: [native resident-context loading and original tool
integration](eve-ec-version-native.md). The test now also compares each original
handler response with the native model. The investigation results below record
the preceding characterization; its original no-production-change scope does
not describe that later implementation.

## Reproducible original-code test

Run `python vmm/tests/test_ec_version_original.py` from the repository root.
The test validates the preserved updater/member provenance through the existing
`inspect_eve_ec` guard, extracts the original command tables, and executes the
registered command-2 handler for each image in Unicorn. Executable bytes are
read-only and unmodified. Original mutex, memcpy, version-selection and string
copy instructions execute; no function is replaced by a successful stub.

The fixtures provide a valid synthetic current-task pointer, uncontended RAM
mutex, mapped flash and NPCX FWCTRL register. They are not physical-chip evidence,
complete EC firmware boot, an interrupt/scheduler model or signature enforcement.
RO and RW are separate selected contexts, not a demonstrated transition between
them. Mutated inactive flash metadata exists only in host-side test memory.

All **36 cases passed**: two original handlers, six scenarios, three initial
response/register patterns. Scenarios cover baseline versions, each invalid
inactive-image cookie, changed inactive version, changed active flash version
with unchanged resident code, and a nonterminated 32-byte inactive version.
The test also checks original code/flash immutability, FWCTRL preservation,
untouched response bytes and actual return to the caller within an instruction
limit. The limit is a hang guard, not a firmware-progress measure.

## Established behavior

- FWCTRL at `0x4000c007`, bit 0, selects RO (set) or RW (clear). Upper bits
  do not change the selection. These tests supply that state; they do not
  establish a hardware reset value by themselves.
- Active version data comes from resident program memory at `0x10088140`.
  Changing the active image's mapped flash string does not change the reply.
- Inactive version data comes from flash offsets `0x180` (RO) or `0x40140`
  (RW), mapped at `0x64000000`. Both cookies must match the resident metadata;
  failure produces an empty version string, while the command still succeeds.
- Reply size is 100 bytes: RO string at 0, RW string at 32, reserved bytes at
  64..95, and little-endian current-image enum at 96 (RO=1, RW=2).
- String copying writes at most 31 characters and one terminator. It does not
  zero-pad the rest of either field. Reserved bytes and bytes after the reply
  remain untouched. Zero-filling a new reply would lose this observable behavior.

## Pinned evidence

The original EC member SHA-256 is
`253fadd84c48be3e20cc2c8f2fddc9b70c1cbec4dcd596777f3ae0a3fd35a4eb`.
RO source revision is `859d2ea997356b7d78cc21be280cbb69dae17908`; RW is
`ba2088ed3d597dee2dbe53419fc769c885aa5b1a`.

The [original system implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/system.c)
defines the active/inactive metadata distinction and GET_VERSION reply.
The [NPCX implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/chip/npcx/system.c)
defines RO_REGION selection. The [string-copy implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/util.c)
explains retained bytes; its downloaded SHA-256 is
`d4ca80dc2d30df63bbbac7fe032c6396536b3e9ff45728c9557782c11b57a11c`.

The [NPCX boot header](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/chip/npcx/header.c)
documents loading RO on hard reset. Its downloaded SHA-256 is
`5905eddc5a1595da66264fbdbed86bc9a640e8db4bc3692a2ebaa276ba1efb6c`.
The preserved image header supplies load address `0x10088000`, entry
`0x10088171`, and length `0x226b0`; an initial loader must not substitute the
source placeholder entry or the full `0x38000` program-memory capacity.
This header inspection is separate from the handler-execution tests.

Generated per-case records remain in ignored `logs/eve-ec-version-original.json`.
Their SHA-256 for this run is
`bf787ad37ca263fb679850e9de4e9ba9106ad8aa4126d52ad1587aab242548a5`.
The existing original dispatch and motion tests also passed (78 and 512
comparisons respectively). No production device code changed, so this research
commit does not claim a new full Windows suite or original-guest boot result.

## Next implementation gate

Implement a bounded program-memory/context loader using the original header,
then derive native GET_VERSION from resident bytes and mapped flash using the
contract above. Validate malformed headers, load bounds, failed-load atomicity,
retained responses and unsupported lifecycle operations. Do not return an
arbitrary running-image enum independently of the modeled resident context.
An emulated image load will not itself prove execution of original EC startup,
RW signature validation, reset completion or a firmware update. After native
integration, rerun the original ectool/flashrom probe and full Windows suite.

Installation, Chrome rendering, STRAP0, ASF01 and authentic firmware handoff
remain unresolved; this evidence does not establish graphical-login progress.
