# VirtIO-net component milestone

This is a host-side modern VirtIO-net PCI function and transport-independent
packet core, now exposed in the Windows runtime as an opt-in guest-visible
component probe. The probe has no packet backend and reports carrier down; it
does not establish ChromeOS networking or sign-in.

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

There is one RX/TX queue pair, using queue indices 0 and 1. The modern PCI
transport is device `1af4:1041`, Ethernet class, with common, notify, ISR, and
device-config capabilities. `virtio_common` exclusively owns the split queues;
net packet processing does not create a second ring or maintain duplicate
indices. Queue size is a power of two up to 256. Ring/DMA validation,
used-ring publication, cross-queue metadata exclusion, and notification
suppression come from the shared `virtio_split` / `virtio_common` path.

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

The host owner must serialize device calls against guest execution and keep
guest RAM/DMA policy stable until each operation completes. The wrapper takes
guest TX work through `virtio_common`, asks the packet core to submit it, and
publishes the used entry only after the backend accepts it. RX writes the
header/frame into guest buffers before publishing completion. A backend is
optional at construction and none is supplied by the Windows runtime. No
default carrier or successful TX is invented. PCI component behavior has
synthetic host-side coverage; there has been no original guest boot using this
PCI function.

## Original guest driver availability

The Zork Beta 16883.23 ROOT-A audit found no `CONFIG_VIRTIO_NET`, no
`virtio_net.ko`, and no `virtio_net` entry in `modules.builtin`, `modules.dep`,
or `modules.alias`. Its extracted embedded config enables generic networking
(`CONFIG_NET=y`, `CONFIG_NETDEVICES=y`) but does not enable the VirtIO driver.
The ROOT-A image SHA-256 is
`cd09c5d9c642bf1692f643c8ef2b7801f82e5718f77a35cbadf2090889724b49`; extracted
config SHA-256 is
`29b364fdc118f273a4c8e304ec52b148872855b3d168b31bb07077762530f109`.
Therefore this original Zork guest cannot bind this virtual network function
without guest changes. This is package-content evidence, not a claim that the
PCI wrapper has been exercised by an original driver.

A separate audit reports Eve 15886.44.0 with `CONFIG_VIRTIO=y`,
`CONFIG_VIRTIO_PCI=y`, and `CONFIG_VIRTIO_NET=m`, with the module and alias in
ROOT-A but not in initramfs. The unmodified kernel loaded that old module in a
diagnostic shell, but the runtime had no VirtIO-net PCI function during that
run. Eve Beta 16883.23.0 was subsequently downloaded and checked separately:
the kernel config and ROOT-A contain no `CONFIG_VIRTIO_NET` or module entries.
Thus the old Eve module result does not establish support in the newer image,
and Eve 16883.23.0 is not a driver-bind target for this function.

## Focused regression

From the repository root:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror `
  -Iinclude -Idevices/virtio_gpu -Idevices/virtio_net `
  tests/test_virtio_net.c devices/virtio_net/virtio_net.c `
  devices/virtio_net/virtio_net_pci.c devices/virtio_gpu/virtio_common.c `
  devices/virtio_gpu/virtio_split.c src/pci_memory_bar.c `
  -o build/test-virtio-net.exe
./build/test-virtio-net.exe
```

The test covers PCI identity/class, modern feature/status setup, queue creation,
rejection of an invalid backend at construction, TX and RX DMA/used-ring effects,
ring wrap, failed DMA without used completion, PCI command-access boundaries,
INTx mask/read-ack/rearm, invalid queue sizes, and backend failure without
successful completion. It is component evidence
only; the native Windows full suite and original ChromeOS guest integration are
separate gates.

## Windows runtime attachment boundary (2026-12-03)

Inspection of `runtime/windows.c` and `devices/e1000/e1000_host_packet.c` /
`devices/e1000/e1000_host_link.c` found no safe complete host-network attachment yet.
The PCI function is attached only with `--virtio-net-probe`, at `00:05.0`
(`1af4:1041`) with BAR0 `0xd2200000/0x1000`. This is disjoint from VirtIO GPU
`00:03.0`/`0xd2000000`, e1000 `00:04.0`/`0xd2100000`, and Link AHCI's
`0xd3000000` BAR. It uses synthetic IRQ5 for both queue and configuration IRQ level
changes, bounded guest-RAM DMA, guest-visible PCI/MMIO dispatch, and system
reset/cleanup. It is disabled by default. No backend is attached, so status
reports carrier down; any notified TX work stops without used completion.

The Npcap path still does not provide safe full packet service:

* `virtio_net_backend` provides TX and a carrier query, but no receive polling
  interface. The PCI wrapper can accept an RX frame from its owner, but the
  runtime has no VirtIO-net receive owner.
* Npcap can send and capture, but the existing provider opens in promiscuous
  mode. Its packet result records FCS provenance as unknown. The e1000 runtime
  intentionally stops at the first captured packet before MAC filtering,
  FCS/checksum handling, RX DMA, used completion, or interrupt delivery.
  Feeding such a packet directly to VirtIO RX could expose unrelated host
  traffic and would assume packet framing that the provider has not established.
* The Npcap provider has no carrier-state operation. Opening an adapter does
  not prove carrier is up, so it cannot truthfully implement
  `virtio_net_backend.link_up`.
* One provider instance rejects a second open capture handle. A separate
  provider could avoid sharing a capture queue with e1000, but would not solve
  the missing carrier or receive-frame contracts.

The independent `devices/net/ethernet_rx_filter` helper accepts frames from
14 through 1514 bytes with FCS explicitly absent. Its 1514-byte maximum covers
an untagged Ethernet frame with a 1500-byte payload; single-tag 802.1Q frames
and jumbo frames are intentionally outside this helper's current contract.
This bound is not evidence about the maximum frame size Npcap returns.

As independent preparation, `devices/net/ethernet_rx_filter.c` adds a bounded
Ethernet destination filter. It accepts the configured unicast MAC, broadcast,
and explicitly joined multicast addresses (or caller-selected all-multicast /
promiscuous policy); it rejects invalid frame lengths and requires the caller
to state that FCS is absent. Unknown or present FCS is rejected. Focused tests
cover these decisions and list bounds. This helper is not wired into Npcap,
e1000, VirtIO-net, or the guest path, and does not resolve Npcap's FCS
provenance.

Windows IP Helper carrier lookup is implemented as the standalone
`devices/net/windows_nic_link` component. It parses an Npcap adapter name,
resolves its GUID to a LUID, reads `MIB_IF_ROW2`, and reports up only when the
matching GUID has `OperStatus == IfOperStatusUp` and
`MediaConnectState == MediaConnectStateConnected`. Invalid names, mismatched
GUIDs, and API failures return unknown; disconnected and down states return
down. The behavior uses the documented
[`ConvertInterfaceGuidToLuid`](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/nf-netioapi-convertinterfaceguidtoluid),
[`GetIfEntry2`](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/nf-netioapi-getifentry2),
and [`MIB_IF_ROW2`](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/ns-netioapi-mib_if_row2)
interfaces. Focused tests cover parsing, case-insensitive hexadecimal GUIDs,
status transitions, mismatches, and API failures; the native Windows build
suite runs those tests. This remains a standalone query, not a VirtIO-net
backend attachment. The receive path still needs an established no-FCS packet
boundary, a bounded destination-MAC/multicast filter, and one owner for RX
polling and `virtio_net_pci_receive`.

The downloaded Nami Beta 16883.23.0 image is a verified network-driver
candidate. Its recovery ZIP SHA-256 is
`dbec7d4c422ed76988238ea99672ace45be999b676798148c4936a953f490de3`; the raw
image SHA-256 is
`61df07820402f72b49d4186c36b8ee0a9df8f289b09d4115b1b5dccc650ba24e`. Its
original kernel is `5.4.302-23889-g53878e86bcb0`; `CONFIG_VIRTIO=y`,
`CONFIG_VIRTIO_PCI=y`, and `CONFIG_VIRTIO_NET=m`. ROOT-A contains the matching
`virtio_net.ko`, `net_failover.ko`, `failover.ko`, and the VirtIO-net PCI alias.
The module dependency hashes and kernel/module build provenance were checked
against this same image. Kernel GPU config has built-in i915, but the checked
ROOT-A locations do not contain a Mesa DRI renderer, so this is a network
candidate rather than a desktop candidate.

### Original Nami guest probe (2026-12-03)

The regression test [`test_nami_virtio_net_guest.py`](../tests/test_nami_virtio_net_guest.py)
boots the extracted original KERN-B from the official Nami Beta 16883.23.0
recovery image, whose SHA-256 is
`61df07820402f72b49d4186c36b8ee0a9df8f289b09d4115b1b5dccc650ba24e`. The
kernel is `5.4.302-23889-g53878e86bcb0`, SHA-256
`019b61871b74cd5246137b2b6ca3cec972e862474beb2d36cda855598a8f6353`. It loads
the original ROOT-A-matched `virtio_net.ko` and dependency chain from the
read-only recovery disk. The diagnostic command line substitutes KERN-A's GUID
for `%U` in the image's original dm-verity table and starts a temporary shell
that mounts proc/sysfs, runs `modprobe -v virtio_net`, then sleeps. This is a
targeted guest integration probe; it is not a normal ChromeOS startup.

Observed guest evidence: dm-verity became ready and ROOT-A mounted read-only;
Linux enabled `virtio-pci 0000:00:05.0`; LoadPin recorded the original module
load; the guest read the MAC configuration, configured RX and TX split rings,
and advanced device status through `0xf`. The regression now also locks the
guest's `1af4:1041` PCI identity and cross-checks the Nami board evidence ledger
at [`boards/nami/board.json`](../boards/nami/board.json). With the slot-5 ACPI
route in place, the trace contained no `PCI INT A: no GSI` warning and no
kernel panic. The run ended at its explicit time limit while the diagnostic
sleep was active. The recovery image hash remained unchanged. Captured log
SHA-256:
`cb51b4830e0fc10aeb9dadcbab385839e616958a5ef3413ea7011b719779a47c1`.

This proves original-driver discovery and queue initialization against the
virtual function. It does not prove TX/RX packet completion, interrupt delivery
from a real packet operation, carrier, Internet access, sign-in, `/dev/dri`,
or a desktop. The function remains opt-in and reports link down without a
backend. The full Windows regression script requires the pinned image and runs
this guest test; a missing image is a failure, not a skipped test.

A separate same-board writable diagnostic clone allowed original
`/sbin/init` to run while preserving all Google KERN/ROOT payloads. The generic
`virtio-pci` transport enabled `00:05.0` during normal startup, but the original
`virtio_net` module did not auto-load in that run. See
[`nami-writable-diagnostic-target.md`](nami-writable-diagnostic-target.md) for
the stateful-disk and normal-init boundary. No normal-start network interface
or packet path is claimed.

For version context, Google announced Stable ChromeOS 16868.37.0 on Dec 2 and
Beta 16883.23.0 on Dec 1. This work uses the verified downloadable Nami Beta
16883.23.0 artifact, not a newer Stable Nami image. The corresponding Nami
recovery artifact for 16868.37.0 was not found during this check. See the
[Stable announcement](https://chromereleases.googleblog.com/2026/12/stable-channel-update-for-chromeos.html),
[Beta announcement](https://chromereleases.googleblog.com/2026/12/beta-channel-update-for-chromeos.html),
and [Nami recovery catalog](https://cros.download/recovery/nami).

Keep the component probe opt-in and packet networking unavailable until an
original guest driver bind and the carrier, FCS, RX ownership, and interrupt
contracts are established. No packet delivery or internet access is claimed.
