# Original Eve LPC negotiation probe

This opt-in device connects the existing protocol-3 framing and read-command
backend to native Windows WHP I/O. It advances original-kernel EC discovery;
it does not complete EC registration, updating, installation, or graphical login.

## Hardware scope and source evidence

`--ec-lpc-probe EC_IMAGE` requires `--eve-userspace-profile`. It opens an exactly
512 KiB EC backing image read-only. The integration test pins the original Eve
updater package and EC member hashes; the CLI itself validates size, not provenance.
An additional SSDT advertises the virtual `GOOG0004` device with byte I/O resources
at 0x200..0x207, 0x800..0x87f, 0x880..0x8ff and 0x900..0x9fe, without an IRQ.
This is a CrOS-Box diagnostic namespace, not a reproduction of physical Eve ACPI.
The default firmware tables and device attachment remain unchanged.

The original kernel [LPC driver](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/platform/chrome/cros_ec_lpc.c)
provides ACPI matching, MEC-first/direct-LPC discovery, byte packet I/O and
optional-IRQ handling. The actual guest parses the new SSDT and uses these paths.
The original EC [NPCX LPC implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/chip/npcx/lpc.c)
and [status definitions](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/include/ec_commands.h)
establish the packet window, trigger, status-bit meaning and response publication.
Both RO and RW revisions and exact downloaded-source hashes are retained in
[evidence](eve-ec-contract-evidence.json). Original source is used as evidence;
the VM does not execute EC firmware.

- Packet RAM is 256 bytes at 0x800. The separate known memory-map bytes provide
  EC ID, ID/event-map versions, and the original host-command flags. Unknown
  memory-map reads stop instead of returning a blanket zero.
- Writing 0xda to command port 0x204 starts LAST_CMD|FROM_HOST (0x0a).
  A scheduler step consumes the command and snapshots the packet, leaving
  LAST_CMD|PROCESSING (0x0c). Polling the status register does not advance work.
- A subsequent scheduler step executes the bounded backend, writes the actual
  framed response into packet RAM and publishes LAST_CMD|TO_HOST (0x09).
  Reading result port 0x200 consumes TO_HOST, leaving LAST_CMD (0x08).
- Unknown backend operations, response results wider than the result port, and
  EC_RES_IN_PROGRESS remain explicit unsupported pending work. In particular,
  the NPCX source suppresses intermediate in-progress replies; this probe does
  not pretend they are final completion or implement their asynchronous lifecycle.
- Scheduler steps model ordering, not physical processing latency. Repeated
  status reads alone cannot generate a response. Packet races during processing,
  unread-result overwrites, empty-result reads and unsupported I/O widths stop.
- Cold initialization clears virtual transport storage. Warm platform reset,
  EC reboot/sysjump, interrupts/events, ACPI EC channels and legacy protocol
  commands remain unsupported. The source-derived flags byte describes the
  intended target contract, not a claim that all advertised protocols work.

## Original-guest result

Google's original Eve kernel 5.4.275-22664-gca5ac6161115 finds the device, reads
`EC` from 0x920/0x921, submits GET_PROTOCOL_INFO (0x000b), consumes the successful
12-byte response, and proceeds to the separate PD-controller query 0x400b.
That command is unimplemented. The VMM exits 1 with
`EC LPC pending command unsupported; no completion published`.

The permanent integration regression uses the original recovery disk read-only,
original installed kernel and original read-only AP/EC images, checking hashes
before and after. It removes the earlier diagnostic init override; the stop is
in original kernel discovery before root/init. Logs include actual port, width,
value, command, response size and the first unsupported command. Reproduction:

```powershell
python vmm/tests/test_ec_lpc_original.py
```

This is successful initial protocol negotiation, not successful overall driver
probe. No `/dev/cros_ec`, flashrom access, EC firmware execution or EC update is
claimed. Existing VirtIO console output remains separate from this early probe.

## Validation

`test_ec_lpc.c` covers pending/processing/publication/acknowledgement, repeated
polls without progress, real packet bytes/checksums, MEC fallback storage,
unsupported operations with unchanged state, malformed packets, result bounds,
in-progress rejection and cold initialization. `test_firmware_identity.c`
checks table publication/checksums, bounds, duplicate attachment rejection and
default restoration. The original-kernel regression checks actual discovery and
reply consumption followed by the precise unsupported PD query.

The complete native Windows suite exited 0 with its final success marker,
including both Gumboz serial-login paths, original Eve visible-console input,
and STRAP0/ASF01 stop regressions. Clang's analyzer reported no LPC diagnostics;
three compiling mutations of busy, acknowledgement and completion behavior failed
the component assertions. Exact source/log hashes, original-guest command and
results are in the [evidence manifest](eve-ec-lpc-evidence.json).
Host component checks and original guest negotiation are separate evidence
categories; neither proves complete EC support.

## Next dependency

Establish the effective original Eve EC dispatch configuration for the separate
PD-controller query. Do not invent an invalid-command result merely because the
kernel can tolerate it. Then implement the supported discovery commands and
features from the same board/source evidence, aiming for original `/dev/cros_ec`
registration and actual flashrom reads before attempting writes or finalization.
The [flash lifecycle](eve-ec-lifecycle.md) remains a prerequisite for safe updates.
The original Chrome renderer still lacks the required VirtIO-compatible libraries;
this EC work does not resolve graphical login.

### Follow-up configuration intake (not implemented behavior)

Pinned RO/RW `include/config.h`, NPCX5M6G chip headers, board header,
`test/test_config.h`, Cortex-M configuration and the Eve task lists were inspected.
Eve includes PDCMD, but preprocessing each revision with its listed HAS_TASK flags
and each RO/RW section leaves CONFIG_HOSTCMD_PD undefined. The probe used Clang's
ARM target and assembly-header mode, avoiding C declarations; it is a configuration
experiment, not a reproduction of the shipped build or command table. Source URLs,
hashes, commands and output hashes are retained in the evidence manifest.
Next establish command lookup for 0x400b before changing its response.

## Subsequent discovery progress

The [original dispatch comparison](eve-ec-discovery.md) supersedes the historical
0x400b stop above: pinned original RO/RW machine code now supports its rejection
and bounded version-query responses. The current original-kernel stop is 0x008d.
