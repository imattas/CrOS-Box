# Eve original-kernel integration probe

## Result

The original Eve KERN-B from recovery build `15886.44.0` was booted with its
original ROOT-B dm-verity command line, `/sbin/init`, and CrOS-Box's existing
VirtIO GPU 2D device. A separate writable copy of the recovery image was
attached as `--target`; the original recovery image stayed unchanged.

Observed behavior:

- Linux `5.4.275-22664-gca5ac6161115` discovered NVMe and mounted the
  dm-verity root read-only.
- The guest enumerated VirtIO GPU PCI device `1af4:1050` at `00:03.0`, enabled
  it, and performed VirtIO MMIO feature negotiation.
- `/sbin/init` started, but the log did not show `virtio_gpu` DRM initialization,
  `frecon` selecting a DRM card, or Windows scanout during the 25-second run.
- ChromeOS reported `chromeos-boot-alert: self_repair` after STATE mounted
  without a journal (`EXT4-fs ... can't mount with commit=600`). The kernel
  later marked the early TSC clocksource unstable. The run ended at its
  configured limit.

This does not contradict Eve's earlier diagnostic run, where an explicit
`modprobe virtio_gpu` loaded the ROOT-A module and the guest exercised VirtIO
DRM, scanout, and input. It shows that the same path does not yet initialize
the driver automatically during this normal-startup probe. Since boot was
already in STATE self-repair, the trace does not establish whether the missing
automatic module load is the only remaining cause. No Chrome renderer or login
was demonstrated.

## Reproduction record

Command shape:

```powershell
build/cros-box.exe --kernel images/eve-kern-b-vmlinuz `
  --target images/eve-writable-boot-clone.img `
  --append '<original Eve KERN-B command line with init=/sbin/init>' `
  --amd-conservative-cpu --virtio-gpu-2d --display --run-seconds 25
```

The original recovery source SHA-256 is
`3931aa759548795818b08498946c16e5467be21ca98b83d4c3104beb15c8bb78`.
Extracted KERN-B SHA-256 is
`5b6ac80c65af6ecc39c6122bfa8eddccd79e631d4aad528f71cde57e56f9314b`.
The separate writable target began with the same image hash; after guest boot
it has SHA-256
`bb5b1ea5109c089a5f646403b905e0642ac5436a136c3a0dbb3a3b9ff17812ea`.
The ignored local boot log SHA-256 is
`f3b228f2a34b193480b3f8fc517e23f83a9bb5f6a0f56a8c2ad23bbc50e53019`.

## Next boundary

Repair or initialize only the disposable target's STATE filesystem using the
original guest tools, then repeat normal startup and trace whether ChromeOS
loads `virtio_gpu` before `frecon`. Keep the source image and guest software
unchanged. Eve remains a separate Kaby Lake profile; the current virtual
firmware identity is still Gumboz, so this is an integration probe rather than
a complete Eve platform.
