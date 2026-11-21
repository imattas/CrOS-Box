# Eve EC motion-count discovery

The opt-in, exact-image-bound Eve EC profile now implements the original
zero-sample `MOTIONSENSE_CMD_DUMP` discovery query. The original kernel accepts
the two-byte reply and next requests USB-PD port discovery (`0x0102`). That
operation remains an explicit unsupported stop. Complete EC registration,
installer finalization and graphical login have not been demonstrated.

## Established contract

The matching [RO motion implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/motion_sense.c)
and [RW implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/ba2088ed3d597dee2dbe53419fc769c885aa5b1a/common/motion_sense.c)
register command `0x002b` with version mask `0x0e`. For DUMP, the response's
module-active flag derives from bit 7 of `EC_MEMMAP_ACC_STATUS`. The sensor
count is six in both original binaries: five physical sensor descriptors and
the activity sensor enabled by Eve's gesture configuration.

The LPC-enabled motion task sets the presence bit before entering its sampling
loop. This flag reports module presence; it does not certify successful sensor
initialization or a valid measurement. The native model has an explicit cold
initialization (status zero) and start transition (OR bit 7). Native EC setup
performs that prologue transition before processing host commands. Repeating
start preserves existing status bits. This is behavioral emulation of the
documented prologue, not execution of the original EC scheduler or firmware.

The DUMP response and read-only LPC byte at port `0x990` reference the same
state. Packet-busy state does not change that memory-map byte. Adjacent
unimplemented sensor-data registers and writes remain unsupported. Cold LPC
initialization removes the borrowed state view; it does not independently
reset the motion device. EC warm reset/sysjump and power transitions are not
implemented by this change.

Only DUMP with `max_sensor_count=0` is implemented. It reads no sensor samples
and returns exactly two bytes. Versions 1, 2 and 3 use the same supported
operation; other versions return the original invalid-version result. Short
parameter buffers, sample requests and other subcommands are explicitly
unsupported and leave the caller's reply untouched. No zero-filled or invented
sensor measurements, FIFO completions, or interrupts are generated.

## Validation scope

`test_ec_motion.c` checks cold/start transitions, repeated start, version
handling, parameter boundaries, all nonzero sample counts and other
subcommands, and absence of reply mutation on unsupported requests.
`test_ec_lpc.c` checks the shared memory-map view, read-only behavior, adjacent
unsupported ports, packet-busy independence and removal of the view on cold
LPC initialization.

`test_ec_motion_original.py` executes the entire original DUMP handler and its
original mutex lock/unlock code in a bounded Thumb harness. It uses synthetic
RAM, an uncontended mutex, and a valid synthetic task-array slot. It does not
stub a function, change executable bytes or claim real scheduler execution.
Across both original images, all 256 input status bytes are compared with the
native handler: 512 comparisons. Tests require the original function to return,
verify its response size and bytes, preserve the status input, and leave the
bytes beyond the two-byte response unchanged.

The original-kernel regression requires the successful motion query followed
by the explicit USB-PD port-query stop. It also retains image hashes and the
test rejecting a modified temporary EC image. The complete Windows suite and
its outcome are recorded in [the evidence manifest](eve-ec-motion-evidence.json).
The full native Windows suite exited 0 with its terminal success marker.
Both preserved Gumboz init/verity/TPM/serial-login paths and the original Eve
visible-console test passed, as did the explicit STRAP0 and ASF01 stops.
Clang static analysis reported no diagnostics for the motion implementation.

## Next dependency

Subsequent [PD discovery and EC registration work](eve-ec-pd-discovery.md)
advances beyond this checkpoint's port-count stop. The following records the
earlier intake boundary.

Derive USB-PD port discovery and its downstream operations from the same pinned
EC build. Initial bounded execution of both original port-count handlers
returns the single byte `02`, matching the board's configured port count;
this checkpoint does not yet implement that command. Port-count metadata
alone does not establish USB-PD controller,
charger, battery or power-role behavior. Keep those stateful operations
unsupported until their contracts are modeled. The original Chrome renderer
dependency and Gumboz STRAP0/ASF01 blockers remain separate.
