# Modern VirtIO common configuration and queue lifecycle

This component connects the two direct split queues to modern common-register
state. It does not yet provide a PCI function, GPU command processor, visible
display, or original-guest graphics integration.

## Source contracts

The model follows [VirtIO 1.2](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html)
sections 2.1/3.1 (status and feature negotiation), 4.1.4.3 (common configuration),
4.1.4.4 (notifications), and 4.1.4.5 (ISR). Features are negotiated before queues
become active; processing requires DRIVER_OK. Queue enable and ISR clear on
reset. ISR read clears the cause; PCI masking changes the line without erasing
the cause. The queue notification layout uses multiplier 2 and offsets 0/1.

The actual original Eve driver is pinned to `ca5ac6161115`:

* [virtio_pci_modern.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/virtio/virtio_pci_modern.c),
  SHA-256 `7594134e4fd0ee53889d90e734cb0191f4716ac32da69bd1580648d82d735008`.
  `vp_get_features`, `vp_finalize_features`, `setup_vq`, and
  `vp_modern_find_vqs` establish the selector, address-half, and enable sequence.
* [virtio_pci.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/include/uapi/linux/virtio_pci.h),
  SHA-256 `41a13306fe5066dd197a6cd52b2dc67b5ac98379fc6225a8e95e50596ea45ad2`.
  Its common configuration is 56 bytes, with split 32-bit queue addresses.

`vmm/tools/check_virtio_pci_source.py` checks those hashes and compiles the
original common structure plus unchanged `vp_get_features`, `vp_get_status`,
`vp_set_status`, and `vp_iowrite64_twopart` bodies against MMIO adapters for this
model. It tests layout, feature/status access and actual split-address writes.
This is execution of extracted original source on the host, **not execution of
Google's kernel binary or original-driver integration in the guest**.

## Implemented behavior

The generic common wrapper offers only VERSION_1. The VirtIO GPU owner adds the
documented EDID bit (feature 1) and consumes it in its command layer.
Unsupported accepted feature bits or omission of VERSION_1 prevent FEATURES_OK from remaining set. Accepted features cannot be
changed after that point. Illegal status-bit clearing and invalid access widths
are rejected. Writing status zero synchronously destroys both queues and clears
feature/status/interrupt state without mutating guest RAM or fabricating a
pending completion.

Each queue has independent size and descriptor/available/used addresses. Enable
creates the validated split queue; failure leaves it disabled. Queue metadata
cannot overlap the other enabled queue, and its metadata is excluded from the
other queue's payload DMA. Enabled queue configuration is immutable until reset.
Address fields support both their 32-bit halves and aligned 64-bit accesses.
An unavailable selected queue reports size zero.

The queue engine requires DRIVER_OK, an enabled queue, and the owner's current
PCI bus-master permission. A notification only validates the queue hint; it does
not create work. Finish performs real response and used-ring writes through the
split queue before latching ISR bit0 for an unsuppressed completion. Multiple
queue causes coalesce. A one-byte ISR read acknowledges the cause, and a later
completion can raise it again. Interrupt Disable masks the reported INTx level
without dropping pending status. No successful GPU command is inferred.

## Owner responsibilities and remaining work

All guest execution and accesses must be serialized across request processing.
The owner must quiesce its command work and reset GPU resources alongside a
transport reset; this transport cannot reset resources it does not own. A pure
DMA policy and stable RAM allocation are required. Dynamic device-specific
configuration is not supported: generation remains zero and no configuration
interrupt is generated.

MSI-X, per-queue reset, indirect descriptors, event-index suppression, packed
rings, notification data, and accelerated GPU features are not offered. MSI-X
vector registers remain NO_VECTOR; attempted assignments fail explicitly.
Unknown registers, invalid queues, illegal enables and DMA failures are surfaced
to the owner, which must not convert them into fabricated successful commands.

Next attach this model to a modern PCI capability/BAR layout, derive bus-master
and interrupt-disable gates from PCI command state, and route its INTx level
through the shared interrupt controller. Then implement the 2D GPU protocol,
resource backing and scanout. The GPU still has no original-guest DRM or login
evidence; Eve's rendering userspace remains an independent compatibility issue.

## Validation

Focused native tests pass for negotiation rejection, status sequencing, two
independent queues, address halves/bounds, immutable active configuration,
response DMA, bus-master gating, notification checks, ISR acknowledgement,
masking, coalescing/rearming, reset cancellation and cross-queue protection.
The pinned-source adapter test also passes and is wired into the native build.
Clang static analysis reported no findings. Four compiling mutation controls
were caught: removal of DRIVER_OK gating, loss of ISR acknowledgement, ignored
PCI interrupt masking, and completion without DMA.

The complete native Windows suite passed with process exit 0 and its final
compatibility-success marker (`logs/native-suite-virtio-common.log`, companion
`.exit` contains 0). The pinned-source adapter was added during that run and
passed separately, including a repeat after the suite completed. Both fresh
`cros-box-installed-tpm.log` and `fresh-20261117-regression-boot.log` contain
dm-verity, original init, TPM readiness and serial login. Eve's existing recovery
CPU-policy test and Gumboz's STRAP0/ASF01 stop tests also passed.

No Google files were modified. These original-guest checks preserve the baseline;
they do not exercise this new transport in a guest or establish graphical login.
