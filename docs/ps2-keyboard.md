# Opt-in PS/2 keyboard for the original Eve guest

`--ps2-keyboard` connects a bounded, untranslated set-2 keyboard/controller
model to ports `0x60/0x64` and legacy IRQ1, and forwards Windows presenter key
events into it. It requires `--display` and the explicit original-kernel option
`i8042.noaux`. This is a keyboard-only virtual interface, not an emulation of
Eve's physical EC or a complete PC keyboard controller. Defaults and the Gumboz
baseline remain unchanged when the option is absent.

## Implemented behavior

The initial virtual firmware state has an unlocked keyboard, system flag set,
AUX disabled, translation disabled and keyboard interrupt disabled. The pinned
original i8042 driver respects an initially untranslated controller. Its direct
port probe discovers this device without adding an ACPI keyboard identity.

Controller reads expose the actual output-buffer state and last command/data
write. Supported commands read/write the control byte, test the controller or
keyboard interface, and disable/enable the keyboard clock. Unsupported control
bits, commands, ports and access widths fail explicitly. Commands complete
synchronously; this model does not simulate an 8042 microcontroller instruction
stream or electrical serial clocks.

Keyboard commands implement ID `AB 83`, echo, resend, set-2 selection/query,
LED state, typematic rate/delay, enable, defaults, disable and reset. Responses
are queued bytes rather than unconditional completion results. Resend retains
the last keyboard byte independently of controller replies. Defaults/disable
preserve LED state as specified by IBM. Reset first publishes ACK, waits for
the host to consume it, resets keyboard state, then completes BAT after 400 ms
and resumes scanning. The delay lies within IBM's documented 300–500 ms reset
BAT interval. Cold creation represents an already initialized virtual keyboard,
not a timed power-on sequence.

The 16-byte queue is bounded. Unsupported operations and insufficient space
return failure without partial packet publication. Reading data lowers IRQ1,
consumes a byte and rearms delivery for remaining work if the interrupt enable
bit is set. Masking preserves queued bytes; unmasking signals pending work.
Host state is owned by the VM thread, alongside the existing PIC.

Conventional PC Windows scan codes map to 86 ordinary keys and the supported extended base
sequences. Key release produces real set-2 break bytes. Host-generated repeat
messages are suppressed; the device's programmed typematic timer emits repeat
make bytes. Focus loss releases tracked keys. Failures stop the opt-in VM
rather than dropping a byte and leaving a potentially stuck key.

## Deliberate limits

- No AUX/mouse, controller translation, scan-code sets 1/3, A20/output-port
  operations or controller reset pulse commands.
- No buffering of new host key events while the controller clock is inhibited
  or a keyboard parameter command suspends scanning; those accesses fail.
- Keyboard commands overlapping unread controller replies or a pending reset
  acknowledgement are unsupported and rejected without discarding that work.
- Changing typematic programming while a key is already repeating is an
  explicit unsupported transition. LED programming preserves the repeating key.
- Pause, PrintScreen, unsupported host scan codes, and shifted/NumLock extended
  navigation sequences stop explicitly. This is not full keyboard coverage.
- Physical serial parity faults, electrical timing and a keyboard MCU/ROM are
  not modeled. Queue exhaustion is an explicit unsupported boundary, not an
  assertion that physical keyboard overflow behaves identically.
- No graphical-login, rendering, completed-installation or firmware-boot claim
  follows from keyboard discovery or evdev events.

## Source contract

IBM's [PS/2 Models 50/60 keyboard technical reference](https://www.ardent-tool.com/docs/pdf/ps2_50-60_techref_ch6_keyboard.pdf),
printed pages 6-22 through 6-27, establishes BAT, command, LED and typematic
semantics; pages 6-33 through 6-35 define the relevant set-2 sequences. The
timer uses the documented delay field and repeat-period formula. The special
shift sequences on page 6-35 are deliberately outside the current host mapping.

Google's original Eve kernel revision `ca5ac6161115` provides an independent
integration contract in `drivers/input/serio/i8042.c`, `include/linux/i8042.h`,
`drivers/input/serio/i8042-x86ia64io.h` and `drivers/input/keyboard/atkbd.c`.
The regression hashes that original atkbd source and compares every ordinary
host mapping and supported extended mapping against its keycode table.

## Verification

`test_ps2_keyboard.c` covers command responses, interrupt masking/rearming,
make/break and extended sequences, repeat timing, timed BAT, LED preservation,
queue wrap/boundaries, unsupported state preservation and reset. The Windows
presenter regression checks repeat suppression, focus-loss release and callback
failure. Five compiling mutations fail the host test: removing a break prefix,
losing interrupt delivery, completing BAT early, discarding an unread controller
reply, and cancelling repeat during LED programming.

`test_eve_keyboard.py` boots the original kernel and verified recovery ROOT-A
with a diagnostic original shell and `atkbd.reset=1`. It sends synthetic
Windows messages to this VM's window, reads whole 24-byte original evdev
records, and checks scan/make/sync followed by scan/break/sync for `KEY_A`.
The release is caused by focus loss. No guest executable is added or modified;
the original kernel, image and ROM hashes are checked before and after.

This is original-driver input integration with synthetic host key messages,
not evidence of physical keystrokes, a Chrome renderer or a clean normal boot.
The independently blocked [Eve renderer](eve-ui-rendering.md) still needs a
compatible original userspace rendering path.

Additional frecon probes did not establish interactive terminal input. The
first used `--no-login`, which the original frecon source treats as a
noninteractive terminal with input disabled. A later `--enable-vt1` probe
displayed the original developer-console `localhost login:` prompt, but the
test key did not change the window. In that diagnostic boot, original udev
failed to start its device monitor with `EPERM`; the input device had no
`ID_INPUT_KEYBOARD` property, which full frecon requires for enumeration.
This records a separate diagnostic-userspace limitation, not a successful
frecon keyboard test or an established root cause for all normal-boot input.

The final native `scripts/test-windows.ps1` run exited 0 with its complete-suite
success marker. Both original Gumboz serial-login integrations passed, including
dm-verity and persistent TPM initialization. Existing STRAP0 and ASF01 stop
regressions remain passing. The original Eve keyboard test passed with all six
expected evdev records. All five compiling mutations were rejected by the host
test, and Clang's static analyzer reported no diagnostics for the keyboard model.
See [the evidence manifest](ps2-keyboard-evidence.json) for source and artifact
hashes, commands, original-guest results and superseded runs. Logs and binaries
are local artifacts and are not committed.

The next input milestone is normal original-userspace discovery and interactive
use, including udev keyboard classification. Rendering remains an independent
dependency; input integration does not resolve the missing compatible Chrome
renderer.

The [subsequent console integration](eve-console-input.md) now establishes udev
keyboard classification under original init and a visible key echo in original
frecon. This supersedes the input-discovery uncertainty for that instrumented
startup; the minimal-shell failure and renderer dependency remain separate.
