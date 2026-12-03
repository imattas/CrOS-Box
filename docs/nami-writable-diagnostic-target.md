# Nami writable diagnostic target

Nami Beta 16883.23.0 is the current-image platform for the VirtIO-net probe.
Its recovery image is read-only and its STATE partition is only 6,761 sectors
(about 3.3 MiB), which is too small for a useful normal-init run. The helper
[`prepare_writable_diagnostic_target.py`](../tools/prepare_writable_diagnostic_target.py)
creates a separate, sparse 64 GiB disk and expands the copied STATE partition.

The builder preserves the original KERN-A, ROOT-A, KERN-B, and ROOT-B payloads
and GUIDs byte for byte. It does not swap the distinct Nami kernel slots. It
extends only STATE to the final GPT-usable LBA, moves the backup GPT to the new
end of disk, updates the protective MBR size, and recalculates both GPT table
and header CRCs. On Windows it uses WSL2 Ubuntu's bounded loop device and
`e2fsck`/`resize2fs` to grow the cloned ext4 STATE filesystem. It verifies the
resulting GPT, non-STATE hashes, and source-image hash before publishing the
target and manifest. An existing target is never overwritten.

## Reproduction

```powershell
python tools/prepare_writable_diagnostic_target.py `
  --source images/all-board-recoveries/nami/chromeos_16883.23.0_nami_recovery_beta-channel_NamiMPKeys-v13.bin `
  --target build/nami-16883.23-writable-diagnostic.img `
  --size-gib 64
```

`--skip-state-resize` exists only for small synthetic GPT tests and does not
produce a useful writable STATE filesystem. Guest runs should use the default
resizing behavior. A 64 GiB image is sparse; the copied ChromeOS partitions
still occupy several gigabytes. The generated target and its JSON manifest are
build artifacts and are not committed.

## Verified build record

The 2026-12-03 target was built from the official Google Nami Beta recovery
image:

| Item | Value |
| --- | --- |
| ChromeOS build | Beta 16883.23.0 |
| Source image SHA-256 | `61df07820402f72b49d4186c36b8ee0a9df8f289b09d4115b1b5dccc650ba24e` |
| Target size | 68,719,476,736 bytes (64 GiB) |
| Target image SHA-256 | `dea3e213a3bcaae3169b9452ec42b5fc2ed38d8539e73d24aad707b648b8c9e6` |
| Target STATE sectors | 125,476,831 |
| KERN-A / KERN-B / ROOT-A / ROOT-B | Original payloads and GUIDs preserved |
| STATE filesystem | `e2fsck -f -y`, `resize2fs`, then `e2fsck -f -n` passed |

Focused tests use a synthetic GPT disk and cover partition preservation,
protective MBR/GPT updates, expanded STATE geometry, source/target isolation,
invalid backup-header rejection, and too-small targets:

```powershell
python tests/test_prepare_writable_diagnostic_target.py -v
```

This is a writable diagnostic clone, not a completed installation. It does
not execute firmware, select a kernel through firmware, enforce Google
signatures, establish production verified-boot state, or prove normal-mode
Google account sign-in.

## Original `/sbin/init` guest run

The original extracted KERN-B was booted directly with its original signed
command line, replacing `%U` with the preserved KERN-A GUID so dm-verity mounts
ROOT-A. The 64 GiB diagnostic clone was the only NVMe disk and remained the
write target; the original recovery image stayed read-only. No installer ran,
and no guest kernel, root file, firmware, or userspace bytes were changed.

The guest reported dm-verity ready, mounted the original ROOT-A read-only, ran
`/sbin/init`, and started udev. There was no kernel panic or root-device wait.
The first clean-state run recorded 605 writes to the diagnostic NVMe. ChromeOS
also emitted `chromeos-boot-alert: self_repair` after the STATE filesystem
reported that `commit=600` could not be used because the recovery-derived
filesystem has no journal. Several Gumboz-profile `cros_configfs` startup jobs
also failed. This is evidence that original init and guest disk writes execute;
it is not a healthy board profile or complete stateful setup.

With `--virtio-net-probe` attached, the original kernel bound the generic
`virtio-pci` transport at `00:05.0` and enabled the PCI function. During normal
startup, no `virtio_net` module load or network interface appeared; the earlier
diagnostic-shell test is still the evidence for loading Google's packaged
module and initializing its queues. This separates normal startup ordering
from the device-model capability.

The repeatable integration regression is
[`test_nami_writable_normal_init.py`](../tests/test_nami_writable_normal_init.py).
It requires the separate target and manifest, checks that KERN-A, KERN-B,
ROOT-A, and ROOT-B match the builder's original partition hashes before and
after the guest run, then verifies the original kernel reaches `/sbin/init`
without panic. Log SHA-256 from the recorded regression run:
`2f6af5c922cbc6fcef6860c3f11e8a388bdb32d0515680464c2127e8f8b947a4`.
The log and target are local ignored artifacts; the source recovery hash
remained `61df07820402f72b49d4186c36b8ee0a9df8f289b09d4115b1b5dccc650ba24e`.

This remains a direct-kernel diagnostic invocation, not an authentic firmware
boot, completed ChromeOS installation, production Verified Boot, or Google
account sign-in. A graphical login is not demonstrated.
