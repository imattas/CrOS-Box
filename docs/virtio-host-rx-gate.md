# Standalone host-to-VirtIO RX gate

`devices/net/virtio_host_rx.c` is a small boundary between the existing host
packet-provider metadata and a future VirtIO-net receive owner. It is not
attached to `runtime/windows.c`, Npcap, or the ChromeOS guest path.

The gate makes three checks before any guest-facing callback:

* Provider-reported frame length must match the supplied byte count.
* `ethernet_rx_filter` must accept the packet destination under the configured
  unicast, broadcast, and multicast policy.
* FCS provenance must be explicitly `E1000_HOST_FCS_ABSENT`. Unknown or present
  FCS is rejected; no bytes are stripped or inferred.

At most one accepted frame is buffered (1514 bytes). The owner should check
`virtio_host_rx_has_pending()` before polling another host packet. A no-RX-buffer
result retains the frame so the owner can retry after the guest posts buffers.
Other delivery errors also retain the frame and are returned distinctly for
owner policy. Calls and the delivery callback must be serialized; the callback
must not reenter this gate.

This is useful for validating safe ingress plumbing with a synthetic provider
that can truthfully mark a complete frame as FCS-absent. The existing Npcap
provider reports `E1000_HOST_FCS_UNKNOWN`, so its captured packets stop at this
gate. This does not establish Npcap FCS behavior, host carrier, DHCP, Internet
access, or ChromeOS networking.

## Focused regression

From the repository root:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror -Idevices/net -Idevices/e1000 -Idevices/virtio_net `
  tests/test_virtio_host_rx.c devices/net/virtio_host_rx.c `
  devices/net/ethernet_rx_filter.c devices/virtio_net/virtio_net.c `
  -o build/test-virtio-host-rx.exe
./build/test-virtio-host-rx.exe
```

Tests cover unknown/present FCS rejection, invalid metadata, destination
filtering, one-frame backpressure, retained no-buffer retry, and delivery-error
retention. They use a synthetic callback, not a real guest or host adapter.
