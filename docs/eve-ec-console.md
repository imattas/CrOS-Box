# Eve EC console buffer and snapshot commands

This implements the Eve NPCX software UART history ring and the host commands
`CONSOLE_SNAPSHOT` (`0x97`, version 0) and `CONSOLE_READ` (`0x98`, versions 0/1).
It advances the EC registration path needed by the original installer. It does
not implement Chrome rendering, EC firmware execution or a physical NPCX UART.

## Evidence and contract

The matching [RO UART-buffer source](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/uart_buffering.c)
and [RW source](https://chromium.googlesource.com/chromiumos/platform/ec/+/ba2088ed3d597dee2dbe53419fc769c885aa5b1a/common/uart_buffering.c)
have identical bytes. The NPCX chip configuration selects a 1,024-byte ring;
both original executable implementations mask indices to ten bits. Neither
the generic 512-byte default nor another board's buffer size is used.

The model maintains the transmit head/tail and four distinct snapshot cursors.
Snapshot records the current head, starts the full-history cursor at its next
slot, skips leading zero bytes, and moves the previous snapshot boundary into
the recent-read cursor. It does not copy or freeze the history buffer.

Version 0 and version-1 `NEXT` use the same full-history consumer. Version-1
`RECENT` uses its own consumer. Reads skip zero bytes, consume at most 247
nonzero bytes, and append a NUL within the 248-byte LPC payload. An already
exhausted cursor returns zero bytes; a nonempty cursor range containing only
zeros returns a one-byte NUL response. Bytes outside the returned payload stay
unchanged in the shared response buffer. Invalid version-1 subcommands return
the original invalid-parameter result; unsupported command versions are
rejected before the handler with invalid-version status.

The internal producer implements the original `__tx_char` behavior: newline
first queues CR, a full ring drops the new byte, and wraparound updates the
recent-retention boundaries. If only one slot is free, CR may be queued while
LF is dropped. This is an actual partial state transition, not an atomic
two-byte operation. An internal drain helper advances only available transmit
bytes and retains their history; it does not claim that physical UART output
occurred. Invalid indices, missing parameter storage and out-of-range drain
requests fail without inventing a completion.

## Native integration and lifetime

The image-bound Eve EC profile dispatches the two commands to this model.
New virtual-device creation zero-initializes its own ring. No original EC
firmware runs, so no original EC boot text is fabricated or replayed into it.
The AP serial port is a different device and is not used as EC console data.
There is currently no native EC UART producer or physical transmit backend;
nonempty histories are exercised through component fixtures and original-code
comparison. Native reads reflect the actual model's buffer, including its
initial empty state.

Snapshots and reads do not reset the device. EC reboot/sysjump, physical UART
registers, interrupt timing, concurrent EC task scheduling and persistence
across host-process restarts remain outside this implementation. The existing
unsupported EC reset behavior is preserved.

## Validation

The native tests cover empty and nonempty history, full/recent consumption,
chunking, CRLF conversion, wraparound, saturation, dropped bytes, invalid
versions/subcommands, invalid state, cold initialization and failure atomicity.

The differential test executes the original unmodified RO and RW snapshot,
read and character-producer instructions in synthetic RAM. It checks all
1,048 bytes of ring/cursor state, result/length, all 248 reply bytes and an
additional response canary after each operation. Forty-eight fixtures per
revision exercise zero, patterned and interspersed-zero histories, boundary
indices, full transmit queues, independent readers and repeated snapshots.
All **2,016 comparisons** pass. This is bounded original-code execution,
not original firmware boot or physical UART validation.

The first native original-kernel probe passed with the explicit
`USB_PD_POWER_INFO` (`0x103`) stop before a console request. A later scheduling
order exercised snapshot and version-1 console read successfully, then stopped
at `GET_UPTIME_INFO` (`0x121`). Both original Eve dispatch tables lack that
command. The expanded original-code dispatch test confirms invalid-command
status for versions 0, 1, 31 and 255, bringing its comparison count to 78.
The model now returns that exact absence result, not synthetic uptime. Unknown
commands outside the explicitly established set still stop.

The final focused probe observed original-kernel snapshot and read success,
the invalid-command uptime response, then the remaining power-info stop.
This proves guest integration of the actual empty model buffer; it does not
prove a physical EC UART producer or nonempty guest-console output. Nonempty
history remains covered by the separate original-code comparisons.

The initial full suite passed before the uptime response was added. A later
focused probe exposed the missing response, so the final code requires its
own complete suite result. Both validation stages and exact guest log hashes
are recorded in [the evidence manifest](eve-ec-console-evidence.json).

The final complete native Windows suite exited 0 with its terminal success
marker. Both Gumboz serial-login logs retain original init, dm-verity, TPM
readiness and login. Original Eve normal startup, scanout and console key echo
passed, as did the preserved STRAP0 and ASF01 explicit-stop tests. No graphical
login, completed fresh installation or authentic firmware boot is established.

## Remaining dependency

Power-info still needs coherent selected-port, supplier, role and source-Rp
state. The original implementation does not justify an all-zero reply.
Flash protection, erase/write, version and reset transitions remain required
for installation. VirtIO display and input do not resolve the independent
Chrome renderer failure; graphical login remains unachieved.

Follow-up: [power/discovery and hash-cache startup](eve-ec-pd-startup.md)
implements the no-supplier power query and related PD metadata operations.
The EC-enabled original kernel now reaches verified ROOT-A and original init,
then stops explicitly on the alternate-mode request documented there.
