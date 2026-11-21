# Eve EC registration and PD discovery

The original Eve kernel now reports `Chrome EC device registered` and finishes
its initial empty MKBP drain. It next requests USB-PD accessory information
(`0x0112`, version 0, one-byte request), which remains an explicit unsupported
stop. This does not demonstrate a usable `/dev/cros_ec`, complete userspace
startup with this EC profile, firmware updates, or successful installation.

## Implemented contracts

* `USB_PD_PORTS` (`0x0102`, version 0) returns one byte, `02`. Both original
  RO/RW handlers and board configurations establish the port count. A version-1
  `GET_CMD_VERSIONS` query for this command returns mask 1. Invalid command
  versions return `EC_RES_INVALID_VERSION`.
* `CHARGE_PORT_COUNT` (`0x0105`), `PCHG_COUNT` (`0x0134`), and the host-sleep
  command (`0x00a9`) are absent from both pinned original dispatch tables.
  Their original lookup returns `EC_RES_INVALID_COMMAND`, regardless of
  requested version. These exact rejections are modeled; unimplemented
  commands present in the original firmware still stop. The kernel handles
  these older-firmware responses and continues discovery. Its peripheral
  charger probe logs an error, which is retained rather than disguised.
* `GET_NEXT_EVENT` (`0x0067`, version 0) returns `EC_RES_UNAVAILABLE` only when
  the model's MKBP source bitmap is empty. That bitmap is separate from LPC
  host events: the existing `INTERFACE_READY` host bit is neither consumed nor
  converted into an MKBP payload. Nonempty MKBP retrieval stops explicitly,
  preserving state and the caller's reply. Other versions are rejected.

The current virtual EC has no MKBP event producer or event-payload FIFO.
Cold initialization starts its source bitmap empty; this does not assert that
a physical Eve board has no pending events at an arbitrary boot phase.
Sensor samples and EC keyboard-matrix events remain unimplemented. Existing
PS/2 input is a separate virtual device. Future producers must populate the
source state and implement delivery before those events can be consumed.

In this original board configuration, `CONFIG_MKBP_USE_HOST_EVENT` makes
`set_host_interrupt(0)` a no-op. Therefore the empty-query path does not clear
host events or acknowledge an emulated interrupt. No success or event payload
is generated when no event exists.

## Evidence and validation

The matching [RO PD source](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/usb_pd_protocol.c)
and [RW PD source](https://chromium.googlesource.com/chromiumos/platform/ec/+/ba2088ed3d597dee2dbe53419fc769c885aa5b1a/common/usb_pd_protocol.c)
implement `hc_pd_ports` from the board's configured count.
The matching [MKBP source](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/mkbp_event.c)
establishes the empty scan and host-event interrupt behavior. Exact source
hashes, original handler comparisons, and guest logs are recorded in
[the evidence manifest](eve-ec-pd-discovery-evidence.json).

`test_ec_dispatch_original.py` now makes 66 comparisons with original Thumb
code, including the port response, its version query, and the absent-command
lookup paths. `test_ec_events_original.py` retains 42 mask comparisons and
adds four empty-MKBP comparisons. These bounded synthetic-RAM executions do
not constitute original EC firmware boot. Native tests cover all command
versions, distinct host/MKBP state, every single pending-source bit, cold
initialization, and unchanged replies/state when work remains unsupported.

The original-kernel regression requires the registration message, each new
reply, the empty MKBP result, and the subsequent accessory-info stop. It
retains original artifact hashes and modified-image rejection. Reproduce:

```powershell
python vmm/tests/test_ec_dispatch_original.py
python vmm/tests/test_ec_events_original.py
python vmm/tests/test_ec_lpc_original.py
powershell -NoProfile -ExecutionPolicy Bypass -File vmm/test-windows.ps1
```

The complete native Windows suite exited 0 with its terminal success marker.
Both Gumboz init/verity/TPM/serial-login paths, the Eve visible console, and
the STRAP0/ASF01 stops passed. Static analysis reported no diagnostics for
the changed read-command and event models. These remain compatibility results,
not completed installation or graphical-login evidence.

## Next dependency

Subsequent [accessory identity and shared-buffer work](eve-ec-accessory-identity.md)
advances beyond this checkpoint's accessory-info stop; the following records
the earlier dependency analysis.

Model the PD port/accessory state behind `USB_PD_DEV_INFO` before replying.
Port count alone does not establish a connected device, identity/hash data,
firmware image selection, charger role or negotiated power. Preserve the
explicit stop until the relevant state initialization and transitions are
supported by the original implementation. Chrome rendering, fresh installer
finalization, and original firmware boot remain separate unfinished work.
