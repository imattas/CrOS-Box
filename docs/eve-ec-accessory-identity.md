# Eve accessory metadata and retained LPC response bytes

The original Eve kernel accepts `USB_PD_DEV_INFO` (`0x0112`, version 0)
and then requests `GET_PANIC_INFO` (`0x00d3`), which remains unsupported.
The registration message is retained. This does not establish a usable
`/dev/cros_ec`, complete EC services, successful installation, or graphical login.

## Transport correction

Original NPCX LPC uses the same shared SRAM for requests and responses. The
request is copied to temporary storage for the handler, but the response
payload is not cleared. The original accessory handler writes a device ID,
conditionally writes a hash, and writes the current-image field. Unwritten
bytes therefore retain SRAM contents. The previous virtual framing path
started every reply with zero bytes and could not represent that behavior.

`ec_host_packet_preserve` now seeds the callback's payload from initialized
response memory. The LPC scheduler supplies its actual packet SRAM contents.
Framing still snapshots the request, generates the real response checksum,
and publishes only after a successful dispatch. Unsupported work leaves the
response and written count unchanged. Length/capacity checks precede any seed
read. Bytes beyond the declared response remain unchanged. The original
`ec_host_packet` API retains its zero-initialized callback behavior for callers
that do not provide shared device memory.

## Pinned identity contract

The original [RO PD implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/usb_pd_protocol.c)
and [RW implementation](https://chromium.googlesource.com/chromiumos/platform/ec/+/ba2088ed3d597dee2dbe53419fc769c885aa5b1a/common/usb_pd_protocol.c)
keep accessory identity in static per-port state. The model initializes two
port records to zero at cold device creation. No accessory or VDM producer is
currently exposed, so no attached-device identity is injected into the guest.

Internal metadata helpers record an ID, 20-byte hash and image value, or clear
only the ID. They are not a physical attach/disconnect implementation and are
not exposed as successful guest commands. The source's full disconnect path
also changes current limits, VBUS, mux and RX state; those operations remain
unimplemented. The guest RW-hash-table command is also still unsupported.

Both original binaries establish this exact packed response layout:

| Offset | Bytes | Behavior |
| --- | --- | --- |
| 0 | 2 | Device ID, little endian |
| 2 | 20 | Hash copied only when device ID is nonzero; otherwise retained |
| 22 | 1 | Reserved byte retained |
| 23 | 4 | Original short-enum image value widened to little-endian 32-bit |

The response is **27 bytes**, not a naturally aligned host structure. The
model uses explicit byte offsets. Ports outside 0/1 return the original
invalid-parameter result; unsupported versions return invalid-version.
Missing parameter bytes and unrelated operations stop without publishing a
reply. Identity invalidation retains stored image/hash metadata, and a later
zero-ID read leaves the hash area of the shared response buffer untouched.

## Tests and evidence

* Native identity tests cover cold state, updates, invalidation, port isolation,
  all invalid byte-sized ports/versions, unsupported commands and bounds.
* Bounded execution of both original accessory handlers checks **128 cases**
  across valid/invalid ports, zero/nonzero IDs, image values and response-buffer
  patterns. The test checks all 32 observed response-memory bytes and verifies
  that the original handler leaves its per-port state unchanged. These use
  synthetic RAM fixtures, not original EC firmware boot or VDM exchanges.
* **45,408 comparisons** with the original RO/RW packet functions cover the
  existing framing path and retained-payload path, including partial handler
  writes, malformed packets and response capacity failures.
* Native packet/LPC tests cover shared-buffer retention, overlapping buffers,
  canaries, oversized replies, unsupported-dispatch atomicity, and scheduled
  response publication. The new LPC retention assertion failed with the old
  zero-filled implementation, then passed with shared-buffer preservation.
* The original-kernel regression requires registration, the successful
  27-byte reply, and the subsequent explicit panic-info stop. Original image
  hashes and modified-EC-image rejection remain enabled.

The full native Windows outcome and exact hashes are recorded in
[the evidence manifest](eve-ec-accessory-evidence.json). No original guest
binary, root filesystem or firmware image was modified.

The complete native Windows suite exited 0 with its terminal success marker.
Both Gumboz init/verity/TPM/serial-login paths, Eve visible-console input, and
the explicit STRAP0/ASF01 stops passed. Clang static analysis reported no
diagnostics for the packet and accessory-identity implementations.

## Next dependency

Subsequent [retained panic-record work](eve-ec-panic.md) advances beyond this
checkpoint's panic-info stop. The paragraph below preserves the earlier
dependency analysis.

Investigate panic-data storage, validity checks, consumption flags, and reset
lifetime before implementing `GET_PANIC_INFO`. An empty record cannot be assumed
without modeling the state that makes it empty. Installer finalization, Chrome's
VirtIO renderer dependency, Gumboz STRAP0, and original-firmware ASF01 remain
separate unfinished work.
