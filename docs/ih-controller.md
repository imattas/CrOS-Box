# Restricted IH acknowledgement and rearm controller

This extends the [IH transport](ih-transport.md) with an explicitly configured,
serialized, one-outstanding-event controller. It is component infrastructure,
not a complete GPU interrupt controller or original AMDGPU integration.

## Evidence and supported scope

The pinned ChromiumOS kernel revision is `f1167629f209`. Its
[`vega10_ih.c`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/vega10_ih.c)
programs RB_ENABLE and ENABLE_INTR, enables RPTR_REARM for MSI, and publishes
the consumer pointer in `vega10_ih_set_rptr` through a doorbell or RPTR register.
SHA-256: `34eadbf18b022e5775225223bbbb085b1b5c1ba35948d5515dd77385db012ec1`.
The original consumer drains available vectors before updating RPTR. SDMA trap
enable and route evidence, and the IH field masks, are recorded in
[the contract audit](ih-interrupt-contract.md) and the transport document.

This supports a restricted full-drain/rearm cycle. It does **not** establish
all physical pending-event transitions. The implementation accepts decoded
source, ring, interrupt and rearm controls, not whole MMIO register writes.
Initial disabled controls are diagnostic state, not claimed silicon defaults.

* An enabled, armed controller publishes one real 32-byte entry, then its
  writeback pointer, then requests delivery through the transport callback.
* Publication leaves the event pending and the controller disarmed. Only
  acknowledgement of the current WPTR consumes it and rearms the controller.
  Acknowledgement itself never generates an interrupt.
* Masked arrivals explicitly return unsupported, without DMA or delivery. This
  does not pretend to implement physical retention or dropping while masked.
* Additional arrivals or reconfiguration while pending explicitly reject,
  preserving unread work. Partial, duplicate and invalid acknowledgements
  reject. Enabled operation without rearm rejects.
* DMA or delivery failure latches the transport stop. Acknowledgement and
  configuration cannot clear it. Already completed memory writes remain real.

Calls and callbacks must be serialized and non-reentrant. The transport's
48-bit bounds, ring alignment and writeback separation checks remain enforced.
No new GPU reset, persistence, timestamp, PCI identity or VRAM behavior is
claimed. Initialization binds a fresh empty instance; it is not a GPU reset.
Ring overflow policy remains unsupported; the controller refuses another event
before capacity is exhausted rather than guessing hardware overflow behavior.

## Tests and evidence boundaries

`test_amd_ih_controller.c` covers all disabled-gate combinations, sixteen
publish/ack cycles across wraparound, exact memory effects, no interrupt on
acknowledgement, invalid pointers, duplicate acknowledgement, pending-work
protection, invalid configuration, and DMA/delivery failure.

The `TEST_IH_CONTROLLER` variant of `whp_apic_delivery_probe.c` executes an
actual synthetic WHP interrupt handler. It reads the published WPTR and sends
that value through a **test-only I/O port 0x84**, binding the guest's consumer
action to the controller. This is not an emulated GPU MMIO address. Two events
must reach the handler with guest acknowledgement between them. Independent
negative controls omit IH acknowledgement or local APIC EOI: the former
explicitly rejects the second TRAP; the latter prevents the second ISR despite
the second submitted interrupt. Thus RPTR acknowledgement and APIC EOI are
observably distinct. SDMA accepts a TRAP only when publication and interrupt
submission succeed; no GPU work is inferred from interrupt delivery.

These are component and synthetic-guest results. Google's original AMDGPU
driver has not exercised this controller. It remains unattached to production
GPU MMIO pending a coherent hardware profile and complete accepted-register
semantics. STRAP0 `0xD10034BC`, the complete VRAM contract and firmware ASF01
`0xFED80901` remain unresolved. No DRM availability or graphical login follows
from these tests.

The next controller dependency is applicable evidence for pending arrivals,
masked retention, partial/same-pointer rearm, disable/reset and overflow. That
evidence must precede expanding the accepted state transitions or attaching
the controller to the original driver's MMIO path.

## Validation on 2026-11-20

The complete native Windows suite (`scripts/test-windows.ps1`) exited 0 and printed
its final compatibility-success message. Local logs are
`logs/native-suite-ih-controller.log` and `.exit`. The controller tests, both
synthetic WHP negative controls, original-source decoder/dispatch oracles,
SDMA/MMHUB and TPM regressions passed. Both preserved original ChromeOS
installed-system serial-login paths passed (`cros-box-installed-tpm.log` and
`fresh-20261117-regression-boot.log`). This was not a fresh installation.

The STRAP0 and ASF01 explicit-stop regressions passed. The original GPU probe
still stopped on the four-byte read at `0xD10034BC`
(`logs/gpu-probe-installed.log`). No original-guest IH integration, AMDGPU
initialization, DRM availability or graphical login was demonstrated.

## Queued fence-to-interrupt integration

The controller WHP probe now fetches FENCE then TRAP from an explicitly
configured SDMA queue in DMA memory. It programs the existing queue register
interface, submits WPTR, services the queue, and checks executed RPTR and its
memory writeback. The delivery callback checks the preceding fence value before
requesting the interrupt; the synthetic guest ISR independently copies that
value for verification. Two batches must produce fence values 1 and 2 and
queue read pointers 24 and 48. The separate transport-only probe is unchanged.

The added `--fail-fence` negative control rejects the actual fence DMA write.
The queued TRAP must not execute: no IH publication or second guest stage is
accepted. Missing IH acknowledgement and missing APIC EOI controls remain.
This uses the existing packet, queue and controller contracts; no new physical
register values or lifecycle semantics are introduced.

The queue producer and scheduling remain host test code, memory is explicit
identity-mapped test RAM, and the interrupt consumer is synthetic. This closes
a test-coverage gap between queue execution and delivery; it does not establish
original AMDGPU submission, GART integration of this path or GPU initialization.

Validation: the complete native Windows suite passed with exit 0 on 2026-11-20
(`logs/native-suite-ih-queue.log` and `.exit`), including queued delivery, all
three negative controls, both original ChromeOS serial-login paths and the
STRAP0/ASF01 stop checks. The original GPU probe still stops at `0xD10034BC`.
