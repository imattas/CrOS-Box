# Eve retained panic records

The original Eve kernel now completes `GET_PANIC_INFO` (`0x00d3`, version 0)
on the new virtual EC's invalid/empty record. It subsequently stops explicitly
at either `USB_PD_POWER_INFO` (`0x0103`) or `CONSOLE_SNAPSHOT` (`0x0097`).
Charger and debugfs work can run in different orders; both stops were observed.
This does not demonstrate complete EC userspace access or installer completion.

## Stored bytes and read semantics

The matching [RO panic source](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/panic_output.c)
and [RW source](https://chromium.googlesource.com/chromiumos/platform/ec/+/ba2088ed3d597dee2dbe53419fc769c885aa5b1a/common/panic_output.c)
place a Cortex-M panic record at the end of usable EC RAM. The headers and
both original executable handlers establish address `0x200c778c`, size 116,
flags byte at offset 2, length word at offset 108, and magic word at offset 112.
The valid magic is `0x21636e50`.

The model stores all 116 bytes. If magic is invalid, a read succeeds with an
empty response and no record mutation. If magic is valid, the model copies the
declared bytes into the reply **before** setting `OLD_HOSTCMD` (bit 2) in the
stored flags. A second read therefore sees the changed stored flags. It does
not clear the record or fabricate an empty result after consumption.

Counts from 0 through 116 are bounded by the modeled region. Larger counts
stop without changing the record or reply. Original firmware can assert on
excessive response sizes; reads into adjacent EC RAM and that assertion path
are not modeled. This handler targets the fixed 256-byte NPCX LPC packet with
248 bytes of response capacity. Unsupported versions return the original
invalid-version result; unrelated commands and invalid host buffers stop.

Cold virtual-device creation initializes its record storage to zero. That is
an explicit new-device state, not a claim about arbitrary physical SRAM after
power-on. The bytes persist across commands for the device's lifetime. This
change does not implement a panic producer, host panic-event notification,
physical EC reset, sysjump, or cross-process retained RAM. Existing unsupported
EC reset paths remain explicit; initialization must not be used as a warm-reset
shortcut. The original `panic_init` event notification and reset lifetime need
separate integration before a real generated panic can be claimed.

## Console version discovery and ordering

One focused run reached a console-read version query before power-info.
Both original command tables advertise mask 3 for `CONSOLE_READ` (`0x0098`),
and original lookup execution confirms that result for query versions 0 and 1.
The bounded version-query implementation now returns that metadata. It does
not imply that console read or snapshot is implemented. Unsupported version
queries log the queried command to make future failures diagnosable.

The guest regression requires EC registration and the successful panic read,
then exactly one unsupported command from the two observed alternatives.
Console-snapshot stops additionally require the successful version reply.
Any different unsupported command fails the test. Three focused runs passed
after this correction, exercising both orderings. An earlier full-suite run
was deliberately aborted after its preceding focused test exposed the ordering
issue; it is not reported as passing. The replacement suite is recorded in
[the evidence manifest](eve-ec-panic-evidence.json).

## Validation scope

Native tests cover every supported record length, multiple flags and repeated
reads, invalid magic, oversized records, invalid versions, cold initialization,
and unchanged state/replies on unsupported work. Bounded execution of the
unmodified original RO/RW handlers performs 256 comparisons of reply memory
and post-read record bytes, including zero-length valid records and two reads
per fixture. These are synthetic retained-RAM fixtures, not original panic
generation or firmware boot. The expanded dispatch test makes 70 original-code
comparisons, including console-version discovery.

The replacement complete native Windows suite exited 0 with its final success
marker. Both Gumboz serial-login paths retained original init, dm-verity and
TPM-ready markers. The original Eve VirtIO console/key-echo regression passed.
The suite also retained the STRAP0 and ASF01 explicit-stop regressions. These
results do not establish Chrome rendering, graphical login or Verified Boot.

No guest kernel, root filesystem, firmware binary or original image is patched.

## Next work

Power-info requires consistent selected-port, supplier, role, source-Rp and
charge-manager state. In the original implementation, even a detached port
reports a source-current capability and leaves some response fields untouched;
an all-zero response is not established. Model this state before replying.
Console snapshot/read requires the original UART buffer's snapshot and
consumer-pointer rules. Preserve both stops until their contracts are modeled.
Fresh installation, Chrome rendering and authentic firmware boot remain
unfinished independently of this panic-record capability.

Follow-up: the [console buffer model](eve-ec-console.md) implements the original
snapshot/read cursor contract with bounded original-code comparison. Power-info
remains independently unsupported; this does not complete EC updating.
