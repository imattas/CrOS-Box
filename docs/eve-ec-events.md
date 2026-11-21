# Stateful EC host-event masks

The opt-in Eve EC now owns three mutable host-event masks and a pending-event
bitmap. Google's original kernel consumes HOST_EVENT_GET_WAKE_MASK (0x008d),
then stops at unimplemented GET_FEATURES (0x000d). Device registration, flashrom
access, installation completion and graphical login are still not demonstrated.

## Implemented state and scope

`ec_events` is separate from packet framing and the read-only flash backend.
Cold virtual initialization clears its masks and pending bitmap. Once the native
LPC host-command interface is initialized, the VM publishes INTERFACE_READY
(event 14, bit 13). The LPC memory-map bytes 0x934..0x937 read that same pending
bitmap in little-endian order, independently of command processing. No physical
battery, lid, power-button or sensor events are invented.

The six version-0 commands operate on actual stored mask words:

| Type | Read | Write |
| --- | --- | --- |
| SMI | 0x0088 | 0x008a |
| SCI | 0x0089 | 0x008b |
| Wake | 0x008d | 0x008e |

Reads produce four bytes. Writes consume the first four parameter bytes and
produce no payload. Invalid command versions return INVALID_VERSION (6);
short parameter blocks and unimplemented commands stop without changing state
or publishing a reply. Additional parameter bytes are ignored as in the original
handlers. This is not a blanket implementation of the host-event command range:
CLEAR, CLEAR_B, GET_B and the ACPI query channel remain unsupported.

The original setter updates status and can request SCI, SMI and wake outputs.
This model only accepts transitions for which
`pending & (smi_mask | sci_mask | wake_mask)` is zero. Nonzero masks are fully
writable/readable when they do not unmask a pending event. A transition requiring
notification is explicitly rejected before mutation or acknowledgement. The
native VM does not pretend to inject a notification or silently discard one.
This conservative boundary does not emulate pulse timing or physical routing.
It also rejects a power-button-only wake intersection: the original wake helper
filters that bit because a separate dedicated GPIO carries it. Neither route is
implemented here, so the zero-intersection condition is deliberately stricter
than the physical wake-output predicate.

Cold initialization is not a host warm reset, EC reboot or sysjump. Those paths
remain unsupported in the EC probe. In particular, no reset path was changed to
clear masks merely to get past discovery. The original NPCX implementation
preserves all three masks across a valid version-1, 12-byte sysjump tag, and
clears them in its applicable chipset-resume hook. Neither lifecycle is claimed
by the cold-only virtual model.

## Evidence

The pinned original RO/RW sources define:

- [LPC event indices](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/include/lpc.h): SMI, SCI, wake.
- [Command handlers](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/host_event_commands.c): readback, parameter and response formats.
- [NPCX LPC state](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/chip/npcx/lpc.c): BSS masks, pending events, memory-map publication, notification requests and lifecycle hooks.
- [Host-command initialization](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/host_command.c): ID publication and INTERFACE_READY. The pinned configuration enables CONFIG_HOSTCMD_EVENTS.

The permanent differential test locates each getter through the exact original
RO/RW command table, decodes its literal/state address, and executes its unmodified
Thumb instructions with read-only executable memory. Seven distinct RAM masks
per getter and section yield 42 comparisons with the native model after actual
mask-write commands. The test does not execute EC initialization or interrupt
handling; synthetic RAM is an explicit function-test input.

Component tests cover all three mask stores, repeated values, cold reset, pending
event changes, parameter bounds, invalid versions, memory-map reads, and atomic
rejection when notification would be required. The transport test confirms that
memory-map reads observe changing shared state and that cold transport setup
requires an explicit event-state attachment.

The original-kernel regression uses the unchanged original kernel, recovery
ROOT-A, AP ROM and EC image and checks their hashes. It requires the successful
wake-mask reply followed by the precise GET_FEATURES stop. It remains an early
kernel-discovery probe, not proof of `/dev/cros_ec` or normal EC initialization.
Full regression outcomes and exact source/log hashes are recorded in
[the evidence manifest](eve-ec-events-evidence.json). The complete native Windows
suite exited 0 with its final success marker, including both Gumboz serial-login
paths, Eve console input, and STRAP0/ASF01 stops. Clang reported no event-model
diagnostics. Compiling mutations that returned constant masks or accepted
notification-required work were caught by the tests.

## Reproduction

From the preserved Windows workspace (with the existing Unicorn/Capstone test
runtime and pinned original artifacts):

```powershell
python vmm/tests/test_ec_events_original.py
python vmm/tests/test_ec_lpc_original.py
powershell -NoProfile -ExecutionPolicy Bypass -File vmm/test-windows.ps1
```

Missing original artifacts are failures, not skipped tests. No generated image,
firmware binary or temporary executable is committed.

## Next dependency

Subsequent work implements the original feature reply with exact image binding;
see [feature discovery and its sensor-query boundary](eve-ec-features.md).
The paragraph below records this event-mask checkpoint's earlier boundary.

Review original GET_FEATURES and the downstream subdevice probes it enables.
A bounded intake run of both original feature handlers produced the same payload,
`ea fe 47 83 00 00 00 00`. That establishes the original advertised feature bits,
not working emulation of those features. This change does not return that payload
or advertise zero features as a shortcut. Event output delivery, lifecycle
persistence and remaining platform services require their own implementations.
The Chrome renderer dependency remains independent of this EC progress.
