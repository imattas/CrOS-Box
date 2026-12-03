# Original Eve console input and VirtIO display

The original Eve userspace can display its developer-console login prompt and
echo a synthetic Windows keypress through the existing PS/2 and VirtIO 2D
models. This is a visible console input/output integration result, not ChromeOS
graphical login, browser rendering, or successful authentication.

## Evidence and corrected diagnosis

The earlier minimal-shell probes failed to start udev's device monitor and
did not establish interactive input. A new boot starts a delayed read-only
observer and then executes the original `/sbin/init`. In this environment the
original udev service runs and classifies `/dev/input/event0` with:

- `ID_INPUT_KEYBOARD=1`
- `ID_BUS=i8042`
- `POWERD_ROLE=internal_keyboard`
- `DEVLINKS=/dev/input/by-path/platform-i8042-serio-0-event-kbd`

Thus the earlier `EPERM` and missing classification do not establish a failure
of keyboard discovery under original service initialization. The root cause of
that minimal-shell udev failure remains unproven and is not bypassed in this run.

Frecon initially reports no monitor. The stock VirtIO GPU module loads later.
Sending Ctrl+Alt+F2 to the VM window reaches original frecon, which retries
display ownership while Chrome is failing, then selects `virtio_gpu` and creates
real scanout resources. The first diagnostic captured images too early; its
identical black screenshots cannot prove console switching failed. Its later
log already contains the successful scanout transactions.

The corrected diagnostic waits for `Windows scanout presented`, then captures
the original developer-console `localhost login:` prompt. A synthetic A press
and release changes the prompt to `localhost login: a`. Both screenshots were
visually inspected. Enter is not sent; authentication is not tested.

The pinned R126 frecon reference already recorded in
[the keyboard evidence](ps2-keyboard-evidence.json) contains the relevant input
classification, Ctrl+Alt+function-key switching and display-ownership retry
logic. Its exact equivalence to the installed binary is not independently
proven; the original guest logs and captured pixels provide the integration
evidence.

## Reproduction and regression

Run from the repository root on the preserved Windows workspace:

```powershell
python tests/test_eve_console.py
```

The regression uses the exact original kernel, existing Eve target/TPM pair,
read-only AP ROM and diagnostic command in
[the evidence manifest](eve-console-evidence.json). It checks ROOT-A, kernel
and ROM hashes before and after. It checks original udev classification,
verifies the Windows message target belongs to this VM, sends Ctrl+Alt+F2,
waits for real scanout and sends A make/break events.

The pixel assertion compares the echoed lowercase `a` to the same glyph in
the original console's existing `Have` line. It also requires preceding text
to remain unchanged. A changing cursor or merely different screenshots cannot
pass that assertion. The coordinates are specific to this profile's 1024x768
mode and original 8x16 console font; a different image/layout needs a deliberate
test update. The test is included in `scripts/test-windows.ps1` for future full runs.

No device implementation or guest file changes are required by this result.
The observer makes this instrumented startup, not the separate clean-init test.
Original ROOT-A remains protected by dm-verity; target STATE writes are normal
guest runtime activity. No image, binary or screenshot is committed.

The new focused regression passed: one test in 130.776 seconds, host exit 0,
all expected glyph/classification assertions satisfied and original hashes
unchanged. This change adds tests and documentation only. The complete native
suite last passed at `d0301d7`; it was not rerun for this change, so this report
does not claim a new full-suite result. The new test will run in future full
regressions alongside the existing Gumboz baseline and explicit-stop tests.

The same regression was rerun from the repository root on 2026-12-01 and
completed successfully (`Ran 1 test in 131.422s`, host exit 0). This confirms
the VirtIO console path remains operational after the KBL resource work; it
does not promote the result to graphical ChromeOS login.

On 2026-12-02, the full suite exposed a timeout in this observer rather than a
VM failure: piping a dump of `/var/log/messages` back through `/dev/kmsg`
delayed the end marker past the test deadline. Bounding the dump to 120 lines
still timed out, while omitting it completed successfully. The regression
retains service, input-device, udev, process, scanout, and pixel assertions.
The focused rerun passed in 130.187 seconds with original image hashes
unchanged.

## Remaining work

Chrome's original userspace renderer remains independently blocked as described
in [the rendering audit](eve-ui-rendering.md). The successful console does not
provide the absent VirtIO Mesa renderer or prove a graphical login. The limited
PS/2 coverage, missing mouse, unfinished installation finalizer and original
firmware execution remain separate requirements. Gumboz STRAP0 and ASF01 stops
are unchanged.
