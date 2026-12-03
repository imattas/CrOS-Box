# Nautilus unchanged-kernel Kaby Lake probe

## Result

The original Nautilus 15886.44.0 KERN-B kernel reaches CrOS-Box's experimental
Kaby Lake i915 profile under WHP. The guest recognizes PCI `8086:591e` as a
virtual Intel GVT-g device, then reads `GEN8_FUSE2` at BAR0+`0x9120` (GPA
`0xd0009120`). The access remains an explicit stop because a Nautilus/Poppy
matched value has not been established. No fabricated value is returned.

The probe issued zero NVMe commands and did not mount ROOT-B. This is a narrow
guest-integration result, not a complete Nautilus profile: CrOS-Box still
advertises Gumboz SMBIOS identity, and the experimental GVT-g device is not
established as the physical Nautilus GPU. No DRM device, frecon scanout, or
login was demonstrated.

## Image and signature evidence

The recovery image is the official Google 15886.44.0 stable Nautilus image.
Hashes identify the exact input artifacts:

| Artifact | SHA-256 |
| --- | --- |
| Recovery image | `f23bbe10beda6f3de3d35adef15e7e24ae7d13fdabad8e324873091baa9facd1` |
| Extracted AP firmware updater | `ab6ca856dd2ad53cd7681c7d52f3860b0cbf0e1c9389f7e464b40c42c4cdc549` |
| KERN-A partition | `2db70a7d3ff33e68710c76bffbde07c353e0b8685b8329face18236d276404ee` |
| KERN-B partition | `e3547ddc4e4e9170494785c956f6c24d57d93f392ff42d08be8e9a07767d4110` |
| Extracted KERN-B kernel | `fe46aaf8168d338738fb6e6f3e02429aa4b9586db25f669ae0bd1de15bb180e6` |
| Explicit-stop serial log | `ed63c6628f9e2f34d06580947361b8ff2674c3f2e65130de2070bc41c0c3ee69` |

The KERN-A recovery signature passed against the AP updater's GBB recovery
key. Offline verification also validated the AP root key → `VBLOCK_A` →
`FW_MAIN_A` → KERN-B chain, and KERN-A's signed `kern_b_hash` matched the
KERN-B partition hash. These are host-side cryptographic checks only: firmware
was not executed, and this does not demonstrate firmware authenticity,
verified-boot state transitions, rollback handling, or a mounted root.

## Guest run

The run used the original KERN-B command line with `%U` replaced by KERN-B's
own GPT GUID. Serial capture options were added; the recovery image was
read-only, and no writable installation target was attached. The guest
reported Linux `5.4.275-22664-gca5ac6161115` and logged:

```text
i915 0000:00:02.0: [drm] Virtual GPU for Intel GVT-g detected.
KBL GPU MMIO read GPA=0xd0009120 size=4 value=0x0 unsupported
NVMe: 0 commands, 0 reads
```

The `0x0` in the diagnostic is the host logger's placeholder in an
unsupported-access message; it is not a value returned to the guest. No
Eve-inferred fuse override was used for this Nautilus result.

## Separate VirtIO-GPU boot attempt

A second read-only run detached the KBL profile and attached CrOS-Box's
VirtIO-GPU 2D device at `00:03.0` (`1af4:1050`). The guest enumerated it and
initialized `virtio-pci`, but the run did not reach a usable root filesystem.
The recovery image's KERN-B command line selects ROOT-B, while the recovery
image contains only a 4096-sector (2 MiB) ROOT-B placeholder. The kernel
reported:

```text
virtio-pci 0000:00:03.0: enabling device (0000 -> 0002)
device-mapper: table: 254:0: verity: Hash device is too small
Waiting for root device /dev/dm-0...
NVMe: 74 commands, 66 reads
```

No `virtio_gpu` driver initialization, DRM device, frecon monitor detection,
scanout, or login was observed. The unchanged ROOT-A package inventory lists
`virtio-gpu.ko`, `i915.ko`, and an Iris DRI renderer, but those files cannot be
used by a boot that never mounts its selected root. This run therefore
identifies a guest-image/install-state prerequisite; it does not validate the
VirtIO 2D path with the Nautilus driver.

The original KERN-B parameters and ROOT-B selection were preserved. We did not
redirect the guest to ROOT-A or enlarge/change the recovery image. The recovery
image remained read-only, with no writable target attached. Serial log
SHA-256: `f71cfbad5fb476ecbc94823e4db7987626d81d94835323f41388846f0d752bd5`.

## Recovery-bound ROOT-A diagnostic

The recovery binding report confirms that recovery KERN-B's signed verity
table can resolve from the KERN-A GUID to ROOT-A. A separate direct-loader run
used that documented pairing, left the Google kernel and root bytes unchanged,
and attached VirtIO-GPU 2D. The kernel mounted verified ROOT-A and ran original
`/sbin/init`. This is a recovery-bound diagnostic invocation, not firmware
selection or a normal installed-slot boot.

ChromeOS attempted STATE writes against the read-only recovery source, logged
filesystem I/O errors and `chromeos-boot-alert: self_repair`, then stopped
making visible progress at the captured time limit. The 50-second trace had no
`virtio_gpu` probe, DRM device, frecon connector, scanout, or login messages.
It therefore confirms init and verified ROOT-A mounting only. Log SHA-256:
`dc03722fdc5477b23dee2ab8897689881b7426dd61711fee2e2bf8c8d01694ee`.

An attempt to run Google's installer against a new sparse 64 GiB target did
not reach the installer. Nautilus KERN-A's direct shell boot did not provide a
usable shell; a follow-up diagnostic with KERN-B and `init=/bin/sh` mounted
ROOT-A but the shell exited as PID 1 and the kernel panicked. The installer
script was not executed, and the target remained byte-for-byte sparse/zero
content. The current local installer helper is Zork-specific, so this result
does not establish a Nautilus installation. Diagnostic log SHA-256:
`17991575d8c36c99b51ae6ef50e7d0173f972515795e6977f63d6c4d3dea1bdc`.

## Packaging opportunity and next boundary

The same ROOT-A package inventory lists `i915.ko` and `virtio-gpu.ko` as
modules, and the ROOT-A filesystem includes an Iris DRI renderer. Public
ChromiumOS board-overlay metadata also enables `crosvm-gpu` and `virtio_gpu`
for Nautilus. This makes a separate VirtIO-GPU boot experiment worth
investigating, but it does not prove that the module loads before `frecon`,
that the renderer stack is complete for this kernel, or that the VMM's VirtIO
profile is compatible. The first prerequisite is an installed Nautilus disk
with a complete, signature/root-hash-consistent selected slot. Do not mix that
path with the Kaby Lake explicit-stop result.

Sources: [Nautilus ChromiumOS board overlay](https://chromium.googlesource.com/chromiumos/overlays/board-overlays/+/a4c5fef0c0d98f02ce343f2b43cdbaac9684b2c3/overlay-nautilus/profiles/base/make.defaults)
and [official ChromeOS device list](https://www.chromium.org/chromium-os/developer-information-for-chrome-os-devices/).

Next, obtain or create a properly installed Nautilus disk with a complete
selected slot and writable STATE, then test its packaged VirtIO-GPU path from
that unchanged guest. Preserve the Poppy fuse stop until evidence supports a
state transition.
