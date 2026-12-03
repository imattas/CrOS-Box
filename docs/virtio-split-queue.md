# Direct split virtqueue component

This is a transport component for the proposed Eve VirtIO GPU, not an attached
PCI GPU or evidence that Google's original driver has initialized graphics.
It changes no Google image, kernel, module or userspace file.

## Evidence and contract

[VirtIO 1.2 sections 2.7.4–2.7.8 and 2.7.13–2.7.14](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html)
define direct descriptor chains, readable-before-writable ordering, available
heads, used entries containing the head and bytes written, 16-bit indices and
notification suppression. The component uses these layouts in little endian.
It publishes response bytes before the used entry and used index. Queue
alignment is 16/2/4 bytes for descriptor/available/used areas, respectively.

The pinned original Eve
[virtgpu_vq.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/virtio/virtgpu_vq.c)
(decoded SHA-256
`3f3a3a6188ca5f9eeaf034a251bfac7d06834c1a02b2e9286bc655dcae0dcb34`)
uses `virtqueue_add_sgs` with readable command/data segments and writable
responses for the control queue. Its cursor queue submits readable segments
without a response buffer. Both forms are supported by this component, including
zero-byte completion for a command that has no response payload.

`virtio_split_take` snapshots and validates a chain before gathering its readable
bytes. A pending chain cannot be replaced by another take. `virtio_split_finish`
checks all actual response and used-ring DMA destinations before writing any of
them. It reports whether a used notification is needed; it does not inject or
acknowledge an interrupt. Failure preserves guest RAM and pending state.

## Owner responsibilities and deliberately bounded scope

The owner must serialize guest RAM, DMA policy and all operations across the
entire take/finish interval. This is not an asynchronous lock-free queue and
does not contain the barriers needed for concurrent guest execution. The RAM
allocation must remain valid; the mandatory DMA policy must be pure. Host
buffers must not alias guest RAM, queue storage or other output parameters.

Creation starts fresh device indices at zero. The driver must initialize its
queue before enabling it. Destroy only frees host state after quiescence; it
does not clear guest RAM or complete pending work. Device reset, queue enable,
PCI bus mastering, status and feature negotiation belong to the future owner.

Supported queue sizes are powers of two from 1 to 256, with at most 64 KiB in
each message direction. INDIRECT_DESC, EVENT_IDX, NOTIFY_ON_EMPTY, IN_ORDER and
packed rings must not be negotiated. Invalid indices, cycles, unsupported
descriptor flags, reverse direction ordering, ring overrun, inaccessible memory
and payload overlap with queue metadata return explicit failure. The future
transport must surface these failures, not manufacture successful GPU replies.

A future command handler must validate and stage its work before finishing the
queue, and commit staged effects while the guest remains stopped. It must not
perform irreversible command effects and then discover that response DMA is
invalid. This component neither interprets GPU commands nor certifies their
success. The generic transport has no Gumboz-specific behavior.

## Tests and current evidence level

`tests/test_virtio_split.c` tests scattered request/response memory effects,
head/length encoding (including a nonzero head), short responses, no-response
commands, single-pending ownership, repeated events, notification suppression,
ring-slot wrapping and a full 16-bit index rollover. Invalid-chain, alignment,
size, DMA-policy, metadata-overlap, host-alias and boundary failures are checked.
A denied completion can be retried without losing the pending request; destruction
does not mutate RAM. Tests are wired into `scripts/build-windows.ps1`.

Focused native tests passed. Three temporary mutation controls were rejected:
ignoring notification suppression, publishing the wrong head, and bypassing
the DMA policy. No temporary binaries or guest artifacts are committed.

The complete native Windows suite passed with process exit 0 and the final
compatibility-success marker (`logs/native-suite-virtio-split.log`, companion
`.exit` contains 0). The expanded boundary tests were also compiled and run
separately during that suite; Clang static analysis reported no findings.
Fresh `cros-box-installed-tpm.log` and `fresh-20261117-regression-boot.log`
both contain original init, dm-verity, TPM readiness and serial login.
The suite also passed Eve's recovery CPU-policy test and the original guest
STRAP0 and firmware ASF01 rejection tests. These preserve baseline behavior;
they do not exercise a VirtIO GPU inside ChromeOS.

This is component correctness evidence only. No VirtIO PCI function is attached
to the original guest yet; there is no new original-driver binding, `/dev/dri`,
scanout or graphical-login evidence. Next implement the modern PCI transport's
feature/status/queue lifecycle and interrupt routing, then a real 2D command
processor with backing-memory transfers and visible display output.

The Gumboz STRAP0 and ASF01 explicit stops remain unchanged. Original Eve's
userspace rendering compatibility remains a separate open requirement, as
recorded in [the candidate audit](virtio-gpu-candidate.md).
