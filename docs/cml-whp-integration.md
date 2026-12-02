# CML GPU WHP integration boundary

The opt-in `--cml-gpu-probe` profile attaches the documented CML GPU component
to the native Windows WHP PCI/MMIO dispatcher. It does not alter the default
Gumboz, VirtIO, or Eve/Kaby Lake profiles.

## Reproduction

The unchanged original Hatch KERN-B image was run with the recorded KERN-B
command line from `docs/hatch-candidate-evidence.json` and the recovery image:

```powershell
.\build\cros-box.exe `
  --kernel images/hatch-kern-b-vmlinuz `
  --disk images/chromeos_16836.33.0_hatch_recovery_stable-channel_HatchMPKeys-v14.bin `
  --append "<recorded KERN-B arguments> console=ttyS0,115200" `
  --cml-gpu-probe --run-seconds 12
```

Recorded SHA-256 values:

| Artifact | SHA-256 |
| --- | --- |
| Hatch KERN-B | `2269f8ccf08879b25515dbfe0483d6ec50f770a1530e42b5a245ae864678143d` |
| Hatch recovery image | `c7e35c901f70eee78ac5b05e8c2ab5238ad39d41d70a8524577dc21f285f3952` |
| Diagnostic log | `d860cbca79b965e6664b87581bb6eb86c934edf8e113f7f1dae027306e1afab6` |

## Observed guest behavior

The original kernel discovered the virtual display function at 00:02.0 and
read vendor/device `8086:9b41`, class `030000`, revision `02`, BAR0 sizing
(`0xff000004`) and BAR2 sizing (`0xf000000c`). It performed no GPU BAR
assignment or memory-enable transition during this run, so no CML MMIO, GGTT,
GMADR, i915 initialization, or interrupt operation was exercised. The guest
reached its normal time limit with NVMe active; no unsupported GPU register
response was fabricated.

No `/dev/dri` or graphical-login evidence was observed. The next dependency is
the Hatch platform's host-bridge/resource-window and ACPI/VBT contract, which
must be established before the guest can enable and map the GPU. The CML device
model remains opt-in and reports platform reset/unsupported operations
explicitly.

## Firmware-style BAR assignment diagnostic

The separate `--cml-gpu-preassigned` option assigns the component's documented
virtual apertures before the guest starts: BAR0 `0xd0000000` (16 MiB) and BAR2
`0xc0000000` (256 MiB). This is an explicit virtual-firmware configuration; it
is not a claim about Comet Lake reset defaults and does not change the default
`--cml-gpu-probe` profile.

With the same unmodified Hatch kernel and image, this mode makes the guest
enable memory space and issue its first CML MMIO transaction. The run stops at
BAR0 offset `0x78000` (`0xd0078000`), an unsupported 8-byte access. No value is
fabricated and no i915/DRM initialization or `/dev/dri` availability is claimed.
This narrows the next dependency to the documented register contract at that
offset (and subsequent platform/IRQ/VBT behavior).

### Hatch i915 integration rerun (2026-12-01)

The unchanged `hatch-kern-a-vmlinuz` was rerun with the hash-pinned Hatch
recovery image, the recorded kernel command line, `--cml-gpu-preassigned`, and
the bounded 12-second WHP run. The kernel discovered `00:02.0` as `8086:9b41`,
enabled the i915 device (`0000 -> 0002`), and then reached the same first
unsupported operation:

```
CML GPU MMIO read GPA=0xd0078000 size=8 value=0x0 unsupported
MMIO emulation failed at GPA 0xd0078000: 0x8
```

The process exited with status 1 because the explicit stop was preserved. The
complete trace is `logs/hatch-i915-integration-20261201.log` with SHA-256
`b49783747858a42b0982dbdd4bbc495af720b0bed36191ec5e93a1783f5240c8`.
No `/dev/dri`, modeset, or graphical-login result was observed. The next
evidence boundary is the documented CML register contract at BAR0+`0x78000`;
do not replace this stop with a guessed value.

## Opt-in Intel PVINFO contract

The follow-up `--cml-gpu-pvinfo` profile combines the preassigned apertures
with the Intel GVT PVINFO software page at BAR0+`0x78000`. Its magic, version,
resource fields, and guarded notification fields follow the pinned
`downloads/hatch-gvt-handlers.c` contract; PVINFO is a virtualization ABI, not
a claim about a physical Comet Lake reset register.

With the unchanged Hatch kernel, the guest reads:

| Access | Result |
| --- | --- |
| BAR0+`0x78000`, 8 bytes | `0x4776544776544776` |
| BAR0+`0x78008`, 2 bytes | version `1` |
| BAR0+`0x78010`, 4 bytes | resource field `0x1c` |

The guest then remains running until the bounded time limit. No unsupported
GPU access, DRM node, or graphical login was observed. Native CML behavior
still leaves PVINFO disabled unless this explicit profile is selected.

### PVINFO source correlation and next stop (2026-12-01)

The pinned `downloads/hatch-gvt-handlers.c` identifies BAR0+`0x78000` as
`VGT_PVINFO_PAGE`, a GVT software page rather than a physical Comet Lake
register. Its handler accepts the header/resource read ranges, treats the
8-byte magic as read-only, and only accepts documented notification, display
ready, PDP, and execlist descriptor writes. The focused
`build/test-cml-gpu-pci.exe` test covers the valid 8-byte header, invalid
offsets and widths, read-only rejection, reset state, and notification fields.

With the explicit `--cml-gpu-pvinfo` profile, the unchanged Hatch kernel read
the PVINFO page and advanced to the next unsupported operation:

```
CML GPU MMIO read GPA=0xd0051000 size=4 value=0x0 unsupported
MMIO emulation failed at GPA 0xd0051000: 0x8
```

This is BAR0+`0x51000` (DFSM), not a PVINFO field. The trace is
`logs/hatch-i915-pvinfo-20261201.log` with SHA-256
`577625900b3485708156647c9569ca82459bd0a367e0a60f970cb4a3a5b3a8da`.
The DFSM contract remains explicit pending source-backed reset, width, and
lifecycle semantics; no value is fabricated and no DRM node is claimed.
