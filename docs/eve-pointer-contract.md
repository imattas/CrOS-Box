# Original Eve pointer-input contract

The original Eve kernel configuration enables `MOUSE_PS2`, `SERIO_I8042` and
evdev, and disables `VIRTIO_INPUT`. This identifies an available original driver
for pointer input without injecting guest software. The current VM still has
only a keyboard interface: no AUX routing, mouse device or Windows pointer
forwarding is implemented. Its existing `i8042.noaux` requirement must not simply
be removed before those contracts exist.

## Executable original-source evidence

Run `python vmm/tools/trace_eve_psmouse.py`. It verifies the retained kernel
configuration and three source hashes, extracts the original functions from
kernel revision `ca5ac6161115`, compiles them on the host, and executes them with
recording callbacks. It never installs these helpers into the guest or alters
Google's kernel. The [manifest](eve-pointer-contract-evidence.json) records
source URLs, hashes, test counts and scope.

The actual original packet helpers pass 2,088,968 combinations of X/Y counts
from -255 through 255 and all eight button combinations. Positive wire Y becomes
negative evdev Y. A zero movement byte decodes as zero even with its sign bit set;
all 256 headers were tested. Consequently a future producer should split a
-256 movement into representable packets instead of encoding sign-plus-zero.
These tests exercise decoder callbacks, not packet framing, input-core event
filtering, IRQ delivery or actual evdev reads.

The original probe helper sends GETID followed by RESET_DIS. It accepts IDs
00, 03, 04 and FF and rejects the other 252 values. Injected GETID failure
propagates; RESET_DIS failure produces a warning but the probe returns success.
Thus successful driver probing alone cannot certify correct reset behavior.

The protocol table names basic PS/2 as `bare`. The original initialize helper
skips rate, resolution and scaling callbacks when `psmouse.proto=bare` is set;
activation still sends ENABLE. Failed activation preserves the prior state.
However, source inspection of `psmouse_extensions` shows RESET_DIS and a full
RESET_BAT before fallback to basic PS/2. Bare mode is **not a reset bypass**.
The script executes the individual helpers, not the full extension-probe path.

The original RESET_BAT validator was tested against all 65,536 response pairs.
It tolerates either a matching BAT byte or a matching ID byte because its error
condition uses `&&`. That tolerance is not permission for the emulator to return
an incorrect or fabricated self-test result. Real reset state and transmission
ordering still have to be implemented from the device contract.

GETID encodes two receive bytes in `psmouse.h`, but the actual `libps2.c`
timeout helper completes non-keyboard IDs after the first response byte. All
256 first-byte cases were checked, including keyboard IDs and the AA special
case. A standard mouse must not invent a second ID byte to satisfy the encoded
count. Mutations dropping X sign, reversing Y incorrectly, or omitting short-ID
completion all failed the harness.

## Controller contract is separate from the mouse

IBM's [October 1990 controller reference](https://www.ardent-tool.com/docs/pdf/ibm_hitrc07.pdf),
printed pages 4–11, provides the controller foundation: status bit 5 distinguishes
AUX output from keyboard/controller data; command-byte bit 1 enables IRQ12;
reading port 60 consumes the output byte and clears its interrupt. A7/A8 control
the AUX interface clock. D3 inserts AUX-tagged output; D4 forwards the next
data byte to the attached device. The mouse must supply its own responses.

The matching original `i8042_check_aux` additionally performs a D3 loopback with
5A, interface-enable checks, then an A5 loopback requiring a real IRQ12 within
250 ms. This must be tested without `i8042.noloop` or an IRQ-test bypass. Default
MUX detection and later controller lifecycle operations must also be inspected;
the current audit does not establish a complete controller model.

## Next implementation and acceptance gates

1. Add AUX provenance and IRQ12 routing to the shared output-buffer path,
   preserving keyboard ordering, masking, queue limits and reset ownership.
   D3 is a controller operation; D4 delegates to a separate mouse device.
2. Implement the mouse's reset/default/enable/ID and motion state using published
   device semantics. Settle reset timing and sampling/counter behavior before
   exposing them; the original driver's permissive checks are not a substitute.
3. Forward bounded Windows movement and button changes, including release on
   focus loss, through that device. Do not move the visible cursor directly in
   response to host input: cursor movement must be requested by guest software.
4. Boot the unchanged Eve kernel, verify AUX IRQ discovery, and read original
   evdev motion and button records. Then preserve the existing keyboard, cursor,
   TPM, firmware-stop and both serial-login regressions.

This is a source-contract milestone. No new mouse hardware, guest pointer event
or graphical login is claimed. No runtime/device code changed, so the full
Windows suite was not rerun; its completed cursor checkpoint remains `d0dcc54`.
The original Eve renderer dependency remains independently unresolved.

Follow-up: the [optional AUX controller model](ps2-aux-controller.md) implements
byte provenance, loopback, transmit ownership and separate interrupt callbacks.
Its host harness passes the original discovery helper, including a missing-IRQ
negative control. A live mouse endpoint and original guest evdev integration
are still pending.
