# VirtIO-net Npcap backend component

## Scope

`devices/net/virtio_npcap_backend.c` adapts the existing Windows Npcap packet
handle and IP Helper link query to CrOS-Box's VirtIO-net backend interface.
Windows runtime attachment is opt-in with `--virtio-net-npcap ADAPTER`; default
VirtIO-net probe runs still have no host packet backend or capture. Npcap and a
live adapter are unavailable in the current test environment, so guest packet
exchange over a real adapter has not been demonstrated.

## Implemented behavior

* Link reports up only when the selected `\\Device\\NPF_{GUID}` resolves to a
  Windows interface whose `OperStatus` is up and media state is connected.
  Invalid adapter identities and API errors report down through the existing
  `virtio_net_backend.link_up` boolean; they do not invent an online state.
* TX accepts Ethernet frames from 14 to 1514 bytes only when the source MAC is
  the configured guest MAC and the selected Windows interface is up. It calls
  the existing Npcap provider. A provider failure returns `false`, so the
  VirtIO split-ring layer does not publish a successful used entry.
* RX polls at most one host frame per call. Frames are filtered to the guest
  unicast MAC, broadcast, or explicitly joined multicast addresses. Other
  unicast/multicast destinations are dropped before guest DMA.
* RX does not poll the host provider while one frame is pending delivery. If
  the guest has no RX buffer, the frame remains in a bounded one-frame slot and
  is retried later. On success, the existing VirtIO PCI model writes its
  12-byte modern header and frame into guest RAM, publishes the actual used
  length and applies the existing interrupt-suppression behavior.
* Before destroying a bound VirtIO PCI instance, the owner must call
  `virtio_npcap_backend_unbind_pci` with that exact instance. Unbind clears the
  borrowed device pointer and discards a frame retained for the old RX queues;
  it leaves the packet handle and installed filter active, so a new PCI
  instance can be bound safely. Wrong-instance and repeated unbinds fail.
  Device status reset does not call unbind: the component leaves a retained
  host-capture frame pending across that reset. The VirtIO reset contract
  resets device/queue state but does not establish a policy for this external
  capture queue, so the backend does not infer a reset-time drop.
* Before PCI binding or RX polling, the component requires a caller-provided
  capture-filter installer to accept a bounded BPF expression containing only
  the configured guest MAC, Ethernet broadcast, and explicitly joined
  multicast MACs. MAC addresses are rendered byte-by-byte as hexadecimal, so
  caller strings cannot inject filter syntax. The expression builder rejects
  invalid/duplicate group entries and leaves a too-small caller buffer
  unchanged. A failed multicast filter update rolls back the newly requested
  group. The backend explicitly reinstalls the prior expression after a failed
  update; if restoration also fails, RX polling is disabled until a later
  successful filter install. It does not assume a failed pcap call preserved
  the active kernel filter. Promiscuous and all-multicast modes are rejected
  by this narrow filter contract instead of silently installing a less
  permissive filter.
* The shared Npcap provider in `devices/e1000/e1000_host_packet.c` now loads
  `pcap_compile`, `pcap_setfilter`, `pcap_freecode`, and `pcap_geterr` and
  exposes a checked filter-install operation for the exact active capture
  handle. Its
  injected-provider tests cover install success, invalid lifecycle calls,
  error reporting, and failure without replacing the recorded prior filter.
* Npcap's live `pcap_pkthdr` API does not report Ethernet FCS provenance. The
  backend therefore rejects unknown-FCS RX by default. A caller must make an
  explicit per-adapter `fcs_absence_asserted` choice before an unknown FCS
  result is treated as absent. Frames marked as FCS-present remain rejected;
  this backend never strips or fabricates FCS bytes.

Npcap's tutorial says the CRC is *normally* absent because adapters remove it
after frame validation; that wording does not establish the behavior of every
adapter and driver. This component keeps that distinction explicit. Its
per-adapter assertion is an operator-provided contract, not a host-observed
fact. See the [Npcap capture tutorial](https://npcap.com/guide/npcap-tutorial.html)
and [`pcap_next_ex`](https://npcap.com/guide/wpcap/pcap_next_ex.html), whose
packet-header description exposes captured and wire lengths but no
FCS-presence field.
The link-state query uses Microsoft's documented
[`ConvertInterfaceGuidToLuid`](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/nf-netioapi-convertinterfaceguidtoluid),
[`GetIfEntry2`](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/nf-netioapi-getifentry2),
and [`MIB_IF_ROW2`](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/ns-netioapi-mib_if_row2)
contract. Guest RX/TX descriptors and used-ring publication continue to use
the existing VirtIO 1.2 and split-ring implementation.

## Focused regression

From the repository root on Windows:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror `
  -Iinclude -Idevices/net -Idevices/e1000 -Idevices/virtio_net -Idevices/virtio_gpu `
  tests/test_virtio_npcap_backend.c `
  devices/net/virtio_npcap_backend.c devices/net/virtio_host_rx.c `
  devices/net/ethernet_rx_filter.c devices/net/windows_nic_link.c `
  devices/e1000/e1000_host_packet.c devices/virtio_net/virtio_net.c `
  devices/virtio_net/virtio_net_pci.c devices/virtio_gpu/virtio_common.c `
  devices/virtio_gpu/virtio_split.c src/pci_memory_bar.c `
  -liphlpapi -o build/test-virtio-npcap-backend.exe
./build/test-virtio-npcap-backend.exe
```

The test covers backend input validation, filter construction/install gating,
bounded buffers, failed multicast filter updates, link state, guest-MAC TX filtering,
provider failure, unknown/present FCS stops, destination filtering, successful
RX DMA and used-ring/IRQ effects, and retention/retry when the guest RX queue is
empty. It also verifies that exact-device unbind discards a retained frame
before PCI destruction and that a fresh PCI instance can be rebound without
receiving that stale frame. It uses injected Windows link and packet-provider
callbacks. It does not load Npcap or test a real adapter.

## Windows runtime attachment

`runtime/windows.c` accepts the explicit adapter form:

```powershell
build/cros-box.exe --kernel KERNEL --virtio-net-npcap '\Device\NPF_{GUID}' `
  --virtio-net-fcs-absent
```

The `--virtio-net-fcs-absent` flag is an operator assertion for this run, not a
detected property. It is optional: without it, the first RX frame whose FCS
provenance is unknown stops the run before guest DMA/completion. A frame marked
FCS-present is rejected either way. The exact NPF adapter is resolved by the
provider's enumerated-device name and its GUID is independently checked against
the Windows interface identity used for carrier state.

The runtime installs the generated BPF expression after opening the adapter
and before constructing/publishing the guest PCI device. Teardown must unbind
the exact PCI instance before destroying it, then close the packet handle and
unload the provider. It polls one frame or retries a retained frame in the
serialized WHP loop; successful RX continues through the existing guest DMA,
used-ring and interrupt behavior. Provider, FCS, and device/DMA failures stop
explicitly. The one shared Npcap provider allows only one active capture
handle, and CLI validation rejects E1000 plus VirtIO capture combinations.
Cleanup unbinds and destroys the PCI device, closes packet handles, then
unloads the Npcap DLL.

1. The focused component test is registered in `scripts/build-windows.ps1`.
   Run
   `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-windows.ps1`
   before making a compatibility claim.
2. Install/use Npcap on a connected test host, verify the chosen adapter's
   FCS-stripping behavior, then test packet exchange with an unchanged original
   Nami guest and capture the guest's first unsupported operation.
3. Keep actual Internet access, DNS/DHCP, ChromeOS sign-in, and desktop status
   unclaimed until the corresponding guest integration is observed.

No files in a ChromeOS recovery image are modified by this component. It does
not change guest PCI identity, assert a link without Windows link evidence, or
claim that Npcap accepted TX means the frame reached the network.
