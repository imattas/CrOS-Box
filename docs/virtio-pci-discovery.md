# VirtIO PCI function and original Eve discovery

The opt-in `--virtio-gpu-probe` attaches a modern VirtIO GPU PCI function at
00:03.0 under native WHP. It is a discovery probe, not a functional GPU. It
stops at the first submitted GPU command without publishing a completion.
Default Gumboz behavior and the separate AMD GPU probe are unchanged.

## Implemented transport

The function exposes `1af4:1050`, revision 1, display-other class `038000` and
INTA. This is an explicitly virtual VirtIO identity, not an Intel/AMD hardware
identity. The [VirtIO specification](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html)
defines modern PCI IDs as 0x1040 plus the device type; GPU is type 16. Sections
4.1.4 and 4.1.4.9 define the capability chain and PCI configuration access window.

BAR0 is a non-prefetchable 32-bit 4 KiB memory BAR. Capability regions are:

| Region | BAR offset | Size |
| --- | --- | --- |
| Common configuration | 0x000 | 56 |
| Queue notification | 0x100 | 4 |
| ISR | 0x200 | 1 |
| GPU configuration callback | 0x300 | 16 |

The fifth capability provides indirect access through PCI configuration space.
Its BAR, offset, length and data window are writable. Valid indirect accesses
reach the same handlers even when PCI memory-space decode is disabled. Invalid
BARs, widths, alignment and holes fail explicitly. Read-only PCI fields ignore
writes according to PCI RO behavior, not as a substitute for device execution.

Memory Space Enable gates MMIO; Bus Master Enable independently gates queue
DMA. Placement validation prevents enabled BAR relocation outside the owner's
window. The Windows probe reserves `0xd2000000..0xd2010000`, uses BAR base
`0xd2000000`, and rejects NVMe relocation into that window. PCI interrupt status
tracks the pending cause even while Interrupt Disable masks INTA. Cause changes,
ISR acknowledgement, mask changes and reset update the owner's level callback.

Validated notifications become coalesced queue hints. The Windows probe reads
the request through the existing checked split queue and reports its opcode,
length and response capacity before stopping; it never fabricates a successful
command. The probe's static GPU configuration declares one proposed scanout,
zero capsets and no dynamic events. There is no GET_DISPLAY_INFO implementation,
framebuffer, rendering or scanout output behind that declaration yet.

Transport reset first requires the GPU owner's synchronous reset callback, then
discards queues, hints and interrupt state while retaining PCI configuration.
The discovery probe owns no GPU resources, so its owner reset has no resource
work to perform. Whole-platform reset with the probe attached remains an
explicit unsupported operation. A future real command processor must reset its
actual resources before reporting reset completion.

## Actual original-guest result

The original Eve recovery kernel and original read-only recovery disk were
booted with the existing opt-in reduced AMD capability profile and original
recovery command line plus the previously retained serial diagnostics. No guest
binary, module, filesystem or firmware was edited or injected.

The new `vmm/tests/test_eve_virtio_pci.py` hashes the original image and kernel
before and after execution. It saves the exact command, executable hash, result
and log hash in `logs/eve-virtio-pci-probe.json`, and serial/MMIO output in the
companion `.log`.

The [retained discovery manifest](eve-virtio-pci-evidence.json) records the run
performed by the regression suite, including the unchanged original-image and
kernel hashes, executable hash and the two negative observations below.

Observed guest/host trace:

```
pci 0000:00:03.0: [1af4:1050] type 00 class 0x038000
pci 0000:00:03.0: attach allowed to drvr virtio-pci [trusted device]
virtio-pci 0000:00:03.0: enabling device (0000 -> 0002)
virtio-pci 0000:00:03.0: PCI INT A: no GSI
VirtIO GPU MMIO write GPA=0xd2000014 size=1 value=0x0
VirtIO GPU MMIO write GPA=0xd2000014 size=1 value=0x1
```

The transport reset/ACKNOWLEDGE accesses succeeded. Recovery `/init` ran and
frecon remained headless until the 20-second deadline (exit 0). No DRIVER_OK
write or GPU command was observed. This proves PCI discovery and original
`virtio-pci` transport access, not binding of the modular `virtio_gpu` driver,
DRM availability, interrupt delivery to the original guest, or graphical login.
`/dev/dri` was not directly inspected during this boot.

## Remaining actionable dependencies

At discovery checkpoint `d0961e9`, the generated DSDT `_PRT` had routes only
for storage devices 00:01.0 and 00:02.0. The INTA callback drove PIC input 10,
but the guest lacked a matching ACPI route for 00:03.0. This was an
implementation gap, not an unknown physical-register dependency.

Follow-up: [the route and initramfs audit](virtio-route-initramfs.md) adds the
matching device-3 route and validates removal of the original guest's no-GSI
warning.

Eve's VirtIO GPU module is packaged in original ROOT-A, whereas this run is
recovery initramfs execution. Establish why it is not loaded in this environment
and reach a boot stage that can use the original module without injecting or
patching it. Do not infer module execution from the built-in PCI transport.
Then implement real 2D commands, backing-memory transfers and visible scanout;
userspace rendering compatibility remains separately unproven.

## Validation scope

Follow-up: the [original VirtIO GPU module diagnostic](eve-virtio-driver.md)
now configures both queues and submits GET_DISPLAY_INFO. It stops without a
GPU completion; recovery discovery results below remain historical evidence.

Native tests cover capability discovery, BAR sizing/relocation, MMIO gates,
indirect register access, invalid accesses, bus-master gating, real response
DMA, reset rejection/cancellation and notification hints. The interrupt callback
is connected to the shared `legacy` PIC model: pending delivery, ACK, EOI,
masking and subsequent delivery are exercised. This is host-side PIC evidence,
not a synthetic WHP interrupt handler or original-guest interrupt test.

Three compiling mutation controls were rejected: ignoring MMIO enable, ignoring
bus-master DMA enable, and incorrectly hiding pending PCI status while masked.
Clang static analysis reported no findings. The complete native suite passed,
including these tests and the new original Eve PCI discovery test:
`logs/native-suite-virtio-pci.log` ends with the compatibility-success marker,
its companion `.exit` contains 0, and the process returned 0. Fresh installed
and fresh-install regression boot logs both contain original init, dm-verity,
TPM readiness and serial login. Gumboz STRAP0/ASF01 stop tests also passed.
These baseline checks do not establish any new original-guest GPU functionality.
