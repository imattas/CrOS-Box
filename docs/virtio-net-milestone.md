# VirtIO-net component milestone

This is a standalone, transport-independent modern VirtIO-net device subset.
It is not wired into the Windows runtime or a board profile, and it does not
establish ChromeOS networking or sign-in.

## Evidence and supported behavior

The implementation follows OASIS [**Virtual I/O Device (VIRTIO) Version 1.2**](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html),
network device sections 5.1.2 through 5.1.6. Section 5.1.2 assigns queue 0 to
RX and queue 1 to TX when only one queue pair is used. Sections 5.1.3 and 5.1.4
define the feature bits and six-byte MAC plus optional status config. Section
5.1.6 defines the packet header and queue behavior. In particular, §5.1.6.4
and §5.1.6.4.1 distinguish the modern 12-byte header from the legacy 10-byte
header and specify `num_buffers` behavior when mergeable buffers are absent.

The offered feature set is `VERSION_1`, `MAC`, and `STATUS`. A driver may
negotiate a subset, but must include `VERSION_1`; unsupported bits and repeated
feature negotiation are rejected. The config read helper exposes the status
field only when `STATUS` was negotiated. Link state is down until an attached
backend reports link up. A link transition changes config generation and calls
the config-change interrupt callback; the device never fabricates carrier.
The six-byte MAC configuration field always exists; its value is meaningful
to the driver only when `MAC` was negotiated.

There is one RX/TX queue pair, using queue indices 0 and 1, and direct split
rings through the existing `virtio_split` implementation. Queue size is a
power of two up to 256. Ring/DMA validation, used-ring publication and
notification suppression come from that shared implementation. Cross-queue
ring overlap is rejected.

TX accepts a readable descriptor chain with the modern 12-byte
`virtio_net_hdr` set to zeroes, followed by an Ethernet packet of at least 14
bytes and no more than 1514 bytes. `num_buffers` is zero in the TX header. The
1514-byte bound is the no-segmentation limit: this model does not negotiate
host TSO/UFO features that permit larger outgoing packets. The older 10-byte header is a
legacy interface and is not implemented. This deliberately excludes checksum
offload, GSO/TSO, mergeable buffers, control queues, multiqueue, and other
optional VirtIO-net features.
Frame bytes are passed unchanged to the attached backend. A used entry with
length zero is published only after the backend accepts the frame. If the
backend fails, the header requests unsupported offload, or DMA validation
fails, the queue is left uncompleted and the caller must stop or reset the
device.

RX accepts a complete Ethernet packet from an attached, link-up backend and
copies a packet up to 1514 bytes with a 12-byte header (`num_buffers=1`, since
`MRG_RXBUF` and guest TSO/UFO are not negotiated)
plus the packet into the next device-writable available buffer. The used entry
reports the exact number of bytes written.
No available buffer returns `NO_RX_BUFFER`; malformed or undersized buffers
produce an explicit error without publishing a successful used entry. TX and
RX raise the queue interrupt callback only when the used-ring notification is
not suppressed. The component does not transform frame bytes or synthesize
checksum/FCS results; a future backend must supply complete packet bytes under
its own documented packet contract.

The owner must serialize device calls against guest execution and keep guest
RAM/DMA policy stable until each operation completes. The owner supplies PCI
transport, BAR/config-space publication, interrupt routing, packet backend,
and any platform-specific lifecycle. PCI integration and original guest boot
have not been implemented or tested.

## Focused regression

From the repository root:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror `
  -Iruntime -Idevices/virtio_gpu -Idevices/virtio_net `
  tests/test_virtio_net.c devices/virtio_net/virtio_net.c `
  devices/virtio_gpu/virtio_split.c -o build/test-virtio-net.exe
./build/test-virtio-net.exe
```

The test covers feature negotiation, config/link state, TX/RX packet effects,
actual used-ring writes, interrupt suppression, ring wrap, reset, invalid queue
geometry, unsupported TX headers, no backend/link down, failed backend send,
DMA failure, and host-pointer rejection. It is component evidence only; the
native Windows full suite and any ChromeOS guest integration are separate gates.
