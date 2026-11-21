# Original Eve EC feature discovery and image binding

The opt-in EC LPC profile now answers `GET_FEATURES` (command `0x000d`,
version 0) with the eight bytes returned by both original Eve EC handlers:
`ea fe 47 83 00 00 00 00`. `GET_CMD_VERSIONS` reports version mask 1 for this
command. Other versions return `EC_RES_INVALID_VERSION`; unsupported feature
operations still stop without publishing a completion.

These are the target firmware's advertised capabilities, not a claim that
CrOS-Box implements all of them. Reducing the feature mask to evade downstream
probes would misrepresent the original device. This change does not do so.

## Exact profile identity

`--ec-lpc-probe` accepts only the original 524288-byte EC member with SHA-256
`253fadd84c48be3e20cc2c8f2fddc9b70c1cbec4dcd596777f3ae0a3fd35a4eb`.
The member is `images/ec-eve.ro-1-1-6585.rw-1-1-6659.bin` inside the original
Eve firmware updater, SHA-256
`fec94200e1e7378ed560538f2f32049cb66b84b55aeb11dca88e7c3d096baf0e`.
The existing read-only file loading path checks this identity before guest
execution. A mismatched image is rejected rather than receiving metadata from
an unrelated firmware profile.

The native implementation uses Windows BCrypt SHA-256 through
`BCryptCreateHash`, `BCryptHashData`, and `BCryptFinishHash`, releasing its
handles on success and failure. This is an image-identity guard, not signature
verification, original firmware execution, or authorization to update flash.

## Independent evidence and tests

The matching [RO host-command implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/host_command.c)
and [RW implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/ba2088ed3d597dee2dbe53419fc769c885aa5b1a/common/host_command.c)
clear the response, populate build-dependent flags, and register only version 0.
The original executable handlers establish the resulting bits for these images.

`test_ec_dispatch_original.py` executes bounded original Thumb machine code
from each pinned RO/RW section. It resolves the feature handler from the
original dispatch table and compares its result, length and payload against
the native model. Response memory starts with nonzero bytes, so clearing the
second feature word is tested. The expanded suite performs 38 comparisons,
including feature-version discovery and the previous command lookup cases.
This harness is not a complete EC firmware boot.

`test_ec_eve_profile.py` compiles and runs the native image-binding tests using
the verified original updater member. Tests cover null/incorrect size,
single-bit mutations at six offsets across the image, and unchanged input
bytes. The original-kernel regression also rejects a modified temporary EC
copy before Linux starts. No original image is modified.

`test_ec_read_commands.c` covers the feature payload and invalid version;
existing framing, flash-read and event-state tests remain enabled. Reproduce:

```powershell
python vmm/tests/test_ec_eve_profile.py
python vmm/tests/test_ec_dispatch_original.py
python vmm/tests/test_ec_lpc_original.py
powershell -NoProfile -ExecutionPolicy Bypass -File vmm/test-windows.ps1
```

## Guest boundary and next dependency

The subsequent [motion-count discovery implementation](eve-ec-motion-discovery.md)
advances past the query described below; this section preserves the feature
checkpoint's observed boundary.

The original Eve kernel accepts the feature reply and next issues motion-sense
command `0x002b`, version 1, with a 13-byte request. Its DUMP subcommand is 0
and requested sensor count is 0. The model logs those fields and explicitly
stops; no sensor response or successful EC registration is fabricated.

The matching kernel's `cros_ec_get_sensor_count` issues this query during
subdevice discovery. The original EC motion-sense implementation derives the
module-active flag from EC memory-map state and reports `ALL_MOTION_SENSORS`,
which can include a gesture activity sensor in addition to physical sensors.
Static inspection of both original DUMP branches confirms a count of six,
consistent with five physical descriptors and the enabled gesture activity
sensor. The branches read the memory-map status byte and shift bit 7 into the
module flag; the count does not establish that flag's current value. The
recorded prefix inspection is not execution of sensor initialization. Next
work must derive the initialization and lifecycle semantics from the matching
EC source and original code before answering the query.

The full validation outcome and pinned evidence are recorded in
[the evidence manifest](eve-ec-features-evidence.json). The complete native
Windows suite exited 0 with its terminal success marker; both Gumboz
init/verity/TPM/serial-login paths, Eve visible console, and existing explicit
hardware stops passed. Clang static analysis reported no diagnostics for the
changed EC command model or native image-binding implementation. EC registration,
firmware update lifecycle and fresh installation remain incomplete. Chrome's
VirtIO userspace renderer dependency, AMD STRAP0, and firmware ASF01 remain
separate blockers. No graphical-login or authentic-firmware-boot claim follows
from these discovery responses.
