# Eve EC contract and protocol-3 packet framing

The missing EC updater interface is implementation work with published source
evidence, not another undocumented GPU-register dependency. The original image
identifies two EC source revisions, both available in Google's repository:

| Image | Version string | Resolved source revision |
|---|---|---|
| RO | `eve_v1.1.6585-859d2ea99` | `859d2ea997356b7d78cc21be280cbb69dae17908` |
| RW | `eve_v1.1.6659-ba2088ed3` | `ba2088ed3d597dee2dbe53419fc769c885aa5b1a` |

These are source revisions named by the original binary, not a claim of a
reproducible firmware build. The original archive/EC hashes remain recorded in
[the finalizer evidence](eve-finalizer-evidence.json).

## Board and guest discovery

The matching [Eve build file](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/board/eve/build.mk)
selects NPCX, variant `npcx5m6g`. Its
[board header](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/board/eve/board.h)
enables LPC and specifies 512 KiB flash. These values must not be borrowed from
Gumboz's Cr50 transport or from a Microchip MEC implementation.

The [original Eve kernel LPC driver](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/platform/chrome/cros_ec_lpc.c)
matches ACPI `GOOG0004` or its listed DMI alternatives. It first tries MEC-style
access and falls back to direct LPC access to read the EC memory-map ID. Adding
an ACPI ID without implementing those transactions is not sufficient. The
driver then queries the protocol and command capabilities before exposing the
EC. The unsupported interface currently remains absent.

The original `cros_ec_query_all` sequence first requests protocol information
for the main EC, then probes the PD passthrough target. It queries supported
versions for `GET_NEXT_EVENT` and `HOST_SLEEP_EVENT`, followed by the host-event
wake mask. The kernel's `cros_ec_dev.c` then queries feature capabilities to
select child devices, including sensors and other EC functions. That adds
command dependencies beyond protocol discovery. Returning zero features or
“invalid command” for every unfinished
handler would not reproduce the board's firmware contract.

The matching [NPCX LPC implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/chip/npcx/lpc.c)
and [command definitions](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/include/ec_commands.h)
establish host data at `0x200`, command/status at `0x204`, a 256-byte packet
window at `0x800`, and EC memory-map access at `0x900`. The packet path copies
the request, processes protocol 3, publishes response bytes and a result byte,
then clears its processing state. Those LPC status/port transitions are **not
implemented by the packet framing module below**.

## Implemented component

`vmm/src/ec_host_packet.c` provides bounded protocol-3 request/response framing
with a separate command-dispatch callback. It is not connected to the VMM bus
and does not advertise an EC, execute firmware or implement EC commands.

The implementation follows `host_packet_receive` and `host_packet_respond` in
the matching [RO host-command source](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/host_command.c)
and is checked against the corresponding RW source too:

- Eight-byte headers, little-endian command/result and length fields, version 3.
- A 256-byte packet bound, including at most 248 payload bytes.
- Zero-sum request checksum over the header and declared payload. LPC padding
  beyond that payload is not checksummed.
- Original error precedence for truncated packets, invalid header version and
  invalid checksum. Error responses contain no payload.
- Response checksum, cleared reserved response field, and the documented
  response-too-big error when a backend reply exceeds available capacity.
- A snapshot permits in-place request/response buffers without corrupting
  request data during dispatch.
- A backend that returns false means implementation is missing: no response
  bytes or completion length are published. This is deliberately distinct from
  a documented EC error result. Backends must reject unsupported work before
  changing their own device state.

The original LPC receive path does not reject the reserved request byte;
it remains part of the checksum. The separate source helper
`host_request_expected_size` does reject it, but NPCX's LPC packet path supplies
the whole window to `host_packet_receive` instead. The model preserves that
distinction rather than imposing behavior from another transport.

The codec is stateless; repeated calls do not retain a previous error, request
or response. It does not model reset persistence, time, IRQs, register widths,
command execution or flash. Those belong to the later controller/backend.

## Tests and evidence categories

`test_ec_host_packet.c` tests valid dispatch and data publication, checksum
failures, size limits, error payload suppression, aliasing, padding, output
canaries, unsupported-operation preservation and invalid API inputs.

`test_ec_packet_original.py` verifies the pinned source hashes and compiles the
two **unmodified original packet functions** with host-only type and command
dispatch shims. It compares 10,320 request/capacity/backend-result combinations
against each original revision, including header and checksum errors, maximum
payload, oversized declarations, reserved bytes and response-size errors.
This exercises original packet algorithms, not original EC machine-code
execution or original guest-driver integration. The shims do not emulate LPC
registers, firmware tasks, reset or command side effects.

Three compiling mutations (ignore request checksum, corrupt response checksum,
and pretend unsupported dispatch succeeded) fail the component test. Clang's
static analyzer reports no diagnostics for the framing module. The evidence
manifest records exact source and validation artifacts.

The complete native Windows suite exited 0 with its final success marker,
including both original Gumboz serial-login paths, Eve normal startup and visible
console input, and existing STRAP0/ASF01 explicit-stop regressions. Both Gumboz
logs retained original init, dm-verity, TPM readiness and `localhost login:`.
This protects existing behavior; it is not an EC integration result.

**Component correctness:** bounded packet framing has independent source
comparison. **Guest integration:** no EC device has been added and no new
original EC-driver success is claimed. **Functional completion:** EC updating,
installation and graphical login remain incomplete.

## Next integration dependency

Implement the NPCX-compatible LPC window/status lifecycle and a separate,
bounded EC command backend. Derive initial discovery commands from the original
kernel query path and real flash/update commands from the original programmer.
Do not advertise unimplemented features or copy physical firmware version
strings as proof of firmware execution. Only add the virtual EC to an explicit
profile once its probe contract is implemented, then require the original
kernel to discover it and original flashrom to read actual modeled state.
Full EC firmware execution and hardware-security equivalence are separate claims.

All source URLs, hashes and retained lookup failures are in
[the contract evidence](eve-ec-contract-evidence.json).

The subsequent [flash/lifecycle intake](eve-ec-lifecycle.md) adds a pinned
read-only EC image inspector, validates the image's FMAP 1.0 layout, and records
the distinction between protected storage and active executable ranges.

The [read-command backend](eve-ec-read-commands.md) subsequently implements
HELLO, protocol information and real bounded flash reads. It remains separate
from LPC routing and does not expose a guest EC yet.

The subsequent [opt-in LPC probe](eve-ec-lpc.md) connects that backend to WHP and
establishes original-kernel protocol negotiation, stopping explicitly at the
unimplemented separate PD query. It does not yet expose a usable EC device.
