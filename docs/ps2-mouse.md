# Original Eve pointer input through virtual PS/2

`--display --ps2-keyboard --ps2-mouse`, with `psmouse.proto=bare` and without
`i8042.noaux`, attaches a generic three-button stream mouse to the optional AUX
controller. This is a virtual input device, not an emulation of Eve's physical
touchpad. Keyboard-only invocation retains its existing no-AUX requirement.

## Contract and boundaries

The mouse model and controller remain separate. D4 transmits an actual command
to the mouse; its reply bytes enter the controller queue with AUX provenance.
The controller drives IRQ12, clears/rearms it on reads and preserves queued
bytes while masked. Device output waits for controller space or clock release.
There is no direct evdev injection or host-side movement of the guest cursor.

The [Cypress PS2D specification, revision E](https://www.infineon.com/assets/row/public/documents/30/396/infineon-ps2d-001-13681-software-module-datasheets-en.pdf),
pages 13–14, establishes the implemented command subset: ID 00, defaults,
reporting enable/disable, sample-rate selection, reset, resend and 1:1 scaling.
Defaults use 100 samples/second and disabled reporting. Rate parameters accept
10/20/40/60/80/100/200. The relevant commands clear real movement counters;
resend reproduces the last fully transmitted packet. Reset disables reporting,
then restores defaults after its ACK leaves the device, before publishing BAT
and ID. This software reset has no claim of physical ASIC timing or firmware
execution. Input arrives in quantized counts, not millimetres.

The preserved PDF SHA-256 is
`7d83e7f797c31cb154a8650c3d90230cbd0957a1676f84d1e113e1c555284ca6`.
The [pinned original Eve driver audit](eve-pointer-contract.md) independently
establishes its bare-protocol probing, reset and packet interpretation. No
driver probe or reset check has been bypassed.

The model supports signed motion in [-255,255], three buttons and timed stream
packets. Unrepresentable counters, unknown commands, remote/wrap/wheel modes,
2:1 scaling, changing resolution, status queries and interrupted device output
remain explicit failures. No overflow-bit behavior is fabricated. Existing
controller queue backpressure is a wait, not a successful transfer.

Keyboard parameters now have a separate pending field from controller commands.
Controller/AUX operations can therefore proceed between a keyboard command and
its parameter. Keyboard commands preserve already-published AUX bytes and do
not mistake them for a keyboard reset ACK. Cancellation of unread keyboard
output remains unsupported rather than silently deleting controller data.

## Windows input policy

The presenter reports relative client-coordinate movement and L/R/M button
state. The first position anchors without motion. Focus loss releases buttons
and resets that anchor. Positive Windows Y becomes negative PS/2 Y; the original
driver converts it back to positive evdev Y. Wheel input is not mapped.

The owner accumulates movement with checked 64-bit arithmetic, splitting large
deltas into representable counts at mouse sampling deadlines. This is host
input policy, not a claim about physical mouse overflow. Motion while reporting
is disabled is discarded by that policy; physical button state is retained.
The standalone device model can still accumulate counts while disabled.
Host sampling may coalesce button changes between samples. Pointer capture
outside the window and physical touchpad gestures are not implemented.

## Evidence levels

Component tests cover packet bytes, sign/bounds, all supported sample rates,
enable/disable, resend, reset ordering, pending output, invalid parameters,
timer overflow, state preservation on failure, Windows coordinate/button
mapping and focus loss. Existing AUX tests additionally cover interleaved
keyboard parameters, controller commands and device replies.
Clang analysis found zero diagnostics in the mouse and controller. Three
temporary mutations (missing Y sign, wrong default rate, and enable retaining
old movement) compiled successfully and were rejected by the component tests.

`test_eve_mouse.py` boots the preserved original Eve kernel and verified
recovery ROOT-A with diagnostic `init=/bin/sh`. Its original i8042/psmouse
drivers discover `PS/2 Generic Mouse`. Synthetic Windows messages produce
exact original evdev records: left press, REL_X +10, REL_Y +20, SYN_REPORT,
left release and SYN_REPORT. The test hashes the kernel, image and AP ROM
before and after; it uses only existing guest shell utilities to capture data.
The initial run already produced those records but failed an overbroad log
check on the existing EC `unsupported system` message. The corrected check
targets PS/2 failures; that original-guest regression passed.

This establishes original-driver input integration, not Chrome pointer handling
or an interactive login. Eve still lacks a demonstrated compatible Chrome
renderer; Gumboz STRAP0 and original-firmware ASF01 stops remain independent.
The next desktop dependency remains the original userspace rendering contract,
as recorded in [the live rendering audit](eve-ui-rendering.md).

Full-suite and preserved baseline results are recorded in
[the evidence manifest](ps2-mouse-evidence.json); do not infer compatibility
from this focused diagnostic alone.

The complete native Windows suite exited 0 with its final success marker.
The new mouse test ran inside that suite, along with the original keyboard,
display and console tests. Both preserved Gumboz boot logs contain original
init, dm-verity, TPM readiness and serial login. STRAP0 and ASF01 stop
regressions remain passing. These are compatibility results, not a graphical
login or an authentic firmware-to-kernel boot.
