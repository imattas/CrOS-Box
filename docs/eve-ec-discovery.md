# Original EC dispatch and version discovery

The opt-in Eve LPC probe now advances past the separate PD-controller query and
the kernel's command-version queries. It stops at HOST_EVENT_GET_WAKE_MASK (0x008d).
This is additional original-kernel discovery, not complete EC registration,
flashrom access, installation success or graphical login.

## Original-image evidence

The exact EC image remains SHA-256
`253fadd84c48be3e20cc2c8f2fddc9b70c1cbec4dcd596777f3ae0a3fd35a4eb`.
The original updater package and EC member are hash-checked before inspection.
Both RO and RW contain command tables with the 12-byte layout defined by the
pinned [host-command header](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/include/host_command.h):
handler pointer, command, version mask. Firmware code loads the actual table
boundaries from its literal pool and scans those entries.

| Section | Flash table offset | Execution address | End address | Entries |
| --- | --- | --- | --- | --- |
| RO | 0x1b4b8 | 0x100a3478 | 0x100a3814 | 77 |
| RW | 0x5bbbc | 0x100a3bbc | 0x100a3f64 | 78 |

RO executable bytes start at flash 0x40; RW starts at 0x40000. Each is loaded
at program-memory address 0x10088000 for the bounded tests, matching the NPCX5M6G
program-memory mapping. Neither table contains command 0x400b or 0x00a9.
GET_CMD_VERSIONS (0x0008) advertises versions 0 and 1; GET_NEXT_EVENT (0x0067)
advertises version 0. Other table entries are recorded as evidence, not silently
implemented or exposed as completed model capabilities.

The prior configuration preprocessing found CONFIG_HOSTCMD_PD undefined, but
that alone was not treated as sufficient to fabricate a reply. The new test
executes the **unmodified original Thumb lookup instructions** in Unicorn, with
read-only executable code and a bounded synthetic RAM/argument area. It executes
the actual R6 table-end literal load, enters command lookup with R4 pointing to
the argument structure, and stops before the diagnostic logging branch.
Both original sections place EC_RES_INVALID_COMMAND (1) in R7 for 0x400b.

The same harness calls each section's original GET_CMD_VERSIONS function, with a
bounded stack and return sentinel. The function reads its own original table
and writes response memory. Both original sections produce the following:

| Queried command | Result | Response |
| --- | --- | --- |
| HELLO, GET_PROTOCOL_INFO, FLASH_READ, GET_NEXT_EVENT | Success | Version mask 1 |
| GET_CMD_VERSIONS | Success | Version mask 3 |
| HOST_SLEEP_EVENT (0x00a9) | INVALID_PARAM (3) | No payload |

This matches the pinned [original C dispatch and lookup](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/host_command.c).
The exact RW source revision, configuration evidence and original-image provenance
remain in the preceding EC evidence manifests. This test executes bounded original
machine-code paths; it does not boot EC firmware, run tasks or reproduce hardware
interrupts, power management, sysjump or security guarantees.

## Implemented scope

The read-command backend now returns the original rejection for **only** the
absent PD protocol-info query 0x400b. Command absence is tested before version
validation, matching original dispatch. Other unimplemented commands, including
0x4011, still return an explicit unsupported result to the VMM.

GET_CMD_VERSIONS accepts version 0's one-byte command and version 1's two-byte
little-endian command. Only the six queries above are modeled, using values
common to both pinned original sections. Invalid command versions return result
6 before parameter handling; short unsafe parameter blocks stop without a reply.
Unknown query targets stop explicitly rather than inventing an absent command.
These discovery answers describe the selected original target contract, not a
claim that GET_NEXT_EVENT or every EC feature is already implemented.

## Guest result and validation

The original Eve kernel now performs:

1. GET_PROTOCOL_INFO: success, 12-byte payload.
2. PD GET_PROTOCOL_INFO (0x400b): original INVALID_COMMAND, no payload.
3. GET_CMD_VERSIONS for GET_NEXT_EVENT: success, version mask 1.
4. GET_CMD_VERSIONS for HOST_SLEEP_EVENT: original INVALID_PARAM, no payload.
5. HOST_EVENT_GET_WAKE_MASK (0x008d): explicit unsupported stop, no completion.

The permanent guest test checks this sequence and unchanged original kernel,
recovery disk, AP ROM and EC image hashes. It stops in kernel discovery before
root/init, so it does not prove `/dev/cros_ec` exists or that updating works.
The original Thumb comparison covers 32 RO/RW cases. Existing source-handler
comparisons, bounded flash-read checks and malformed/unsupported parameter tests
remain enabled. Full Windows regression results and precise source/log hashes
are recorded in [the evidence manifest](eve-ec-discovery-evidence.json).
The full native Windows suite exited 0 with its final success marker, including
both Gumboz serial-login paths, original Eve console input and existing
STRAP0/ASF01 explicit-stop checks. Clang reported no backend diagnostics.
Two compiling mutations (wrong PD error and wrong command-version mask) were
rejected by comparison with the original machine-code results.

## Next engineering dependency

Implement real host-event mask state, beginning with the read path required by
0x008d. The pinned `common/host_event_commands.c` reads LPC mask state;
`chip/npcx/lpc.c` owns the masks, updates event outputs and has reset/sysjump rules.
The next step must distinguish cold initial state, AP-set masks and restored
masks. Do not return a convenient constant or claim working wake interrupts.
Original EC feature discovery, device registration, flash lifecycle and update
integration still follow. Chrome's missing VirtIO-compatible renderer remains
an independent graphical-login blocker.

A follow-up bounded getter experiment supplied five different RAM mask values to
each original RO/RW handler; all ten executions returned the supplied value with
a four-byte payload. This supports a mutable-state implementation, not a constant
reply. It does not prove reset state, event delivery or sysjump persistence.
The source hashes, handler addresses and observed state addresses are retained
in the evidence manifest for the next implementation.

The subsequent [stateful event-mask implementation](eve-ec-events.md) supersedes
the historical 0x008d stop above. The current original-kernel stop is GET_FEATURES
(0x000d); notification-required transitions remain explicit unsupported work.
