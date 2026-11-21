# PCODE transport completion is not CDCLK approval

The original driver's acceptance rules are now executable in
`vmm/tools/trace_kbl_pcode_protocol.py`. They establish a transport contract but
do not justify returning a successful CDCLK preparation response from CrOS-Box.
The probe found two ways a superficial mailbox model could incorrectly satisfy
the driver: echoing the request data, and using an unrecognized completion status.

## Pinned evidence

The original Hatch source at `a4b7ca125cbd`:

* [intel_pcode.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/intel_pcode.c),
  SHA-256 `21be7349cab2993b9c4e6e4f72dd95fa942dd8f982a47bbff8d15f7f92743921`.
* [i915_reg.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/i915_reg.h),
  SHA-256 `9f7a8fdae0a6d81e6eb88a8202d484c4056c211abd4811d2c9c4e7d50601efd4`.

Files were retrieved through Gitiles and inspected locally. The source identifies
the mailbox as outside the forcewake domain; that does not establish power/reset
readiness or permission to return arbitrary completion data.

## Driver-observed transaction

`__snb_pcode_rw` first reads mailbox `0x138124`. If bit 31, named
`GEN6_PCODE_READY`, is already set, it returns `-EAGAIN` without writing anything.
For a new transaction it writes DATA at `0x138128`, DATA1 at `0x13812c`, then the
mailbox with bit 31 set plus command/parameters. It polls for that bit to clear.
Here the bit is a pending/busy indicator despite its source name.

A poll timeout returns `-ETIMEDOUT` before reading response data. A completed
read fetches response DATA (and DATA1 when requested) and decodes mailbox status
from the low byte. For generation 9 the driver uses `gen7_check_mailbox_status`.
Thus low bits represent the submitted command on issue and completion status
when returned; they must not be treated as a permanent command register.

`skl_pcode_try_request` additionally checks `(response & reply_mask) == reply`.
CDCLK preparation uses command 7, request 3, mask 1, expected value 1. Request 3
already satisfies that mask. Clearing busy and leaving DATA unchanged would pass
this check without proving that any clock-change preparation occurred.

The driver's unknown-status branch invokes `MISSING_CASE` and returns zero.
Consequently an arbitrary status is not a reliable way to signal unsupported
hardware behavior. CrOS-Box must retain an explicit unsupported operation until
the applicable status/command behavior is established.

## Executed checks

```powershell
.venv-tools/Scripts/python.exe vmm/tools/trace_kbl_pcode_protocol.py
```

The probe hash-checks both sources, compiles the unchanged status decoders,
transaction helper and request predicate, and runs seven fixtures:

| Scripted input | Original helper result |
| --- | --- |
| Busy on initial read | `-EAGAIN`, no writes or completion poll |
| Poll timeout | `-ETIMEDOUT`, no response-data read |
| Completed status 0, response 0 | Transport success, acknowledgement false |
| Completed status 0, response 1 | Acknowledgement true |
| Completed status 0, response 3 | Acknowledgement true, illustrating the echo trap |
| Completed status 3, response 1 | `-EINVAL`, acknowledgement false |
| Completed unknown status 7, response 1 | Diagnostic branch, acknowledgement true |

All seven fixtures passed with compiler warnings treated as errors. The harness
asserts DATA/DATA1/mailbox write order, command, bit 31 and poll arguments. Its
completion values are explicit fault/test inputs, never proposed device responses.
The outer timed retry loops are inspected in source but not executed here; this
does not test physical completion latency or scheduling.

## Feasibility boundary and next action

The transport's software-facing sequence is established. Missing from this
evidence are power-on mailbox contents, reset/cancellation semantics, behavior
for competing accesses, and the PCU policy/state transitions that make command 7
safe to acknowledge. The KBL PRM register indices inspected so far do not supply
a mailbox entry; that limited index search is not proof documentation does not
exist elsewhere.

The next useful evidence is a published PCODE command-7/power sequencing contract
or an implementation whose actual power/CDCLK owner is independently established.
A standalone mailbox that merely clears busy, echoes DATA or reports success
would not resolve the [clock startup dependency](kbl-clock-startup.md), so none
was attached to the guest in this change. Documented power-well and display
resource behavior can still be developed independently while preserving this
boundary.

Only this source probe and documentation changed. No original guest software or
virtual device changed, and the Windows suite was not rerun. The last device
validation remains the passing suite at `652065a`. There is no new original i915,
DRM or graphical-login evidence; the overall CrOS-Box goal remains active.

Follow-up: the [power-well ownership component](kbl-power-wells.md) now models
independent requests and completion state. It does not supply PCU approval or
infer clock readiness from a request.
