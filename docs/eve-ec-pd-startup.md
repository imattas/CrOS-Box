# Eve EC power, discovery and accessory hash-cache startup

The original Eve kernel now exercises power-info and USB-PD identity queries
for both ports and accepts accessory hash-cache writes. The EC-enabled probe
reaches the original verified root filesystem and `/sbin/init`, without the
previous diagnostic init override. The validated `USB_PD_SET_AMODE` (`0x117`)
request now completes its source-defined parameter checks and returns the
handler's success result for the cold/no-partner case. No VDM, HPD, or display
mode is fabricated. The bounded guest run advances beyond that request and
continues issuing PD discovery traffic until its host deadline; this is not a
completed installation, EC negotiation, or graphical-login result.

## Power-info contract

The pinned [RO charge-manager source](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/charge_manager.c)
and [RW source](https://chromium.googlesource.com/chromiumos/platform/ec/+/ba2088ed3d597dee2dbe53419fc769c885aa5b1a/common/charge_manager.c)
derive the no-supplier response from connection, power-role, partner capability
and retained source-Rp state. The model implements that query, not a constant
all-zero response. The 16-byte reply contains disconnected/source role, type
NONE, partner dual-role capability, zero maximum voltage, source voltage 5 V
only for a connected source, 500/1,500/3,000 mA source-current capability from
Rp, and zero maximum input power. The original handler leaves reserved byte 3
and current-limit bytes 10–11 untouched; the LPC shared-response path retains
those bytes.

Cold virtual-device creation sets no selected port/supplier, uninitialized
supplier current/voltage (-1), detached ports and Rp 1.5 A. The Rp default comes
from the pinned `CONFIG_USB_PD_PULLUP`, not the board's separate 3 A maximum
single-source policy. This is a defined virtual initial state, not a claim
that original EC startup tasks or physical PD negotiation have executed.
No native producer currently attaches a PD partner or sources physical power.

Active suppliers, a selected charging port, invalid port/Rp/capability state
and charging-port alias `0xff` without a selected port stop explicitly. The
model does not invent ramp, ADC, charger measurements or invalid-port assertion
results. Source-role fixtures test query semantics only, not electrical power
delivery. EC reset/sysjump and PD attach/detach policy remain unimplemented.

The original RO has eight suppliers and RW has nine (RW adds TYPEC_DTS).
Their capability/Rp fields and PD task-state offsets differ. The original-code
test derives and checks each layout separately. The native abstract state has
capacity for nine supplier entries and rejects any active supplier; it does
not expose a guessed common RAM layout or supplier enumeration to the guest.

## Remote discovery and hash records

The pinned [RO PD policy](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/usb_pd_policy.c)
and [RW policy](https://chromium.googlesource.com/chromiumos/platform/ec/+/ba2088ed3d597dee2dbe53419fc769c885aa5b1a/common/usb_pd_policy.c)
define discovery command `0x113`. The model retains three identity words per
port, separately from accessory RW-hash metadata. It extracts VID from the
identity header's low 16 bits, product type from bits 29:27, and PID from the
product word's high 16 bits. The five-byte response writes PID only when VID
is nonzero; otherwise those shared reply bytes survive. Invalid ports return
the original invalid-parameter result. Cold identities are empty. There is no
VDM receiver or alternate-mode activation behind this query.

The pinned [RO protocol](https://chromium.googlesource.com/chromiumos/platform/ec/+/859d2ea997356b7d78cc21be280cbb69dae17908/common/usb_pd_protocol.c)
and [RW protocol](https://chromium.googlesource.com/chromiumos/platform/ec/+/ba2088ed3d597dee2dbe53419fc769c885aa5b1a/common/usb_pd_protocol.c)
define `RW_HASH_ENTRY` (`0x111`). Its four-entry cache stores the entire packed
27-byte host record. An existing device ID replaces its first matching entry
without advancing the insertion cursor; a new ID replaces the current cyclic
slot and advances the cursor modulo four. Device ID zero returns invalid
parameter without mutation. Short records and invalid internal cursor state
stop; unsupported versions return invalid-version status. Reads of per-port
accessory identity are not confused with these host-provided expected hashes.

These are real memory writes, not successful no-ops. They do not write flash,
authenticate a connected accessory, perform an update or establish Verified
Boot. Cold device creation initializes the cache; an AP restart is not used
to silently erase EC state. Physical EC reset semantics remain separate work.

## Evidence and validation

Native tests cover reply retention, current/role/capability combinations,
invalid ports and state, explicit charging rejection, identity extraction,
cache insertion, duplicate replacement, eviction, version checks and cold
initialization. Static analysis of all three model files reports no diagnostics.

Bounded execution of the original unmodified firmware handlers provides:

* 288 power-info comparisons across both ports, three Rp settings, three partner
  capabilities, connection/role combinations and two shared-buffer seeds.
* 256 discovery comparisons covering all product types, absent/present VID,
  invalid ports and retained reply bytes.
* 230 sequential hash-cache comparisons covering zero IDs, duplicate IDs,
  cyclic eviction and complete copied records.

The tests verify response bytes and memory effects, not just return codes.
The first power-info comparison exposed the RO/RW layout difference; correcting
the fixtures resolved it without changing the model's reply semantics.

Three focused original-kernel runs passed the strengthened integration test.
Their logs contain successful queries for both ports, five successful hash
record writes, dm-verity and original init. All stop explicitly at the same
alternate-mode operation. The probe uses the original recovery image's ROOT-A
read-only; it is not evidence that an installation target was finalized or
that all normal services initialized. Source image, kernel, AP and EC hashes
are verified before/after the probe. Device traces and serial output are
captured on separate streams; their concatenation is not a precise timing
trace across streams.

Exact sources, fixture layouts, commands, hashes and full-suite results are
recorded in [the evidence manifest](eve-ec-pd-startup-evidence.json).

The complete native Windows suite exited 0 with its final success marker.
Both Gumboz serial-login paths retained original init, dm-verity and TPM-ready
markers. Original Eve normal startup, scanout and console key echo passed.
STRAP0 and ASF01 remain explicit stops in their passing regression tests.

After the source-backed SET_AMODE boundary, `test_ec_lpc_original.py` passes
with the original guest returning to the host deadline rather than stopping at
an unsupported 0x0117 request. The log contains repeated successful 0x0117
responses and later PD discovery requests; the deadline is retained as an
integration limit, not promoted to successful negotiation.

## Original userspace character-device probe

A separate read-only diagnostic boot mounts proc/sysfs/devtmpfs and invokes
the original `/usr/sbin/ectool --interface=dev hello`, followed by a planned
original flashrom identification probe. It lists a real `/dev/cros_ec` character
device, then stops at unsupported `GET_VERSION` (`0x0002`, version 0, no request
payload) during ectool initialization. No HELLO result is observed and flashrom
is not reached. The VM exit is 1, not a successful completed diagnostic. All
source image/kernel/AP/EC hashes remain unchanged.

This establishes the original character-device discovery gate and an original
userspace command reaching the virtual EC transport. It does not establish a
usable full EC API or firmware updating. Unlike the normal-init regression,
this probe uses a diagnostic shell as init; its results are recorded separately.

## Next dependency

The remaining alternate-mode work is real policy-engine allocation, supported
SVID/mode state, callback behavior and VDM-send semantics. The command boundary
is now source-backed, but its success is deliberately not treated as mode entry.
Do not advertise a partner, VDM transmission, HPD state or display ownership
until those contracts are modeled and exercised by original guest traffic.

For the now-observed character-device path, implement `GET_VERSION` from the
original image and a coherent modeled firmware-copy/lifecycle state. Do not
fabricate a running firmware identity or imply verified EC firmware execution.
The [original-code version-query characterization](eve-ec-version-contract.md)
now establishes resident-versus-flash metadata, cookie validation and retained
reply-byte behavior in 36 controlled cases; native implementation was pending
at that checkpoint.
That implementation is now recorded separately in the [native version/context
report](eve-ec-version-native.md): original ectool HELLO passes and flashrom
advances to the FLASH_INFO version-query stop. The earlier probe above is retained
as historical evidence, not the current first stop for that diagnostic.
Flash geometry/protection, erase/write and reset remain necessary for installer
completion. Chrome rendering and original firmware execution remain independent
unfinished requirements.
