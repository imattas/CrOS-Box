# VirtIO interrupt route and recovery module boundary

The generated CrOS-Box DSDT now maps device `00:03.x`, INTA, to GSI/PIC input
10. The Windows VirtIO callback already drives that input. Existing storage
routes to inputs 6 and 13 are unchanged. This is the virtual platform's wiring,
not a claim about the physical Eve or Gumboz routing tables.

[ACPI 6.6, _PRT](https://uefi.org/specs/ACPI/6.6/06_Device_Configuration.html)
defines pin zero as INTA and a zero Source as a direct GSI mapping. The added
package is `(0x3ffff, 0, 0, 10)`. The generator and checked-in AML header were
updated together; `generate_dsdt.py --check` verifies reproducibility.

The strengthened original Eve regression failed against the preceding binary
because `PCI INT A: no GSI` was present, then passed after this change. Both
that warning and `can't derive routing for PCI INT A` disappear. Original
`virtio-pci` still resets the transport and reaches ACKNOWLEDGE; recovery init
and headless frecon continue running. There is still no DRIVER_OK, GPU command,
original GPU interrupt-handler execution, or graphical-login evidence.

The [route regression manifest](eve-virtio-route-evidence.json) retains the
current command and hashes, separately from the earlier no-GSI discovery run.

## Why recovery does not provide the packaged GPU module

The original ROOT-A inventory establishes `CONFIG_DRM_VIRTIO_GPU=m` and the
actual `virtio-gpu.ko` payload and dependencies. That is a different filesystem
from the embedded recovery initramfs currently executing `/init`.

`vmm/tools/inspect_eve_initramfs.py` performs a reproducible read-only inspection:

1. Require the original Eve KERN-A extracted kernel SHA-256
   `fe891b3686ddfdafdf883a67a6337ac979a239f3682681f5a8abca2c16f54b0d`.
2. Read bzImage payload metadata and decompress its XZ payload in host memory.
3. Locate `.init.data` through the ELF64 section table, rather than a hardcoded
   archive offset, and require exactly one XZ/newc archive there.
4. Validate and enumerate archive entries without extracting guest paths into
   the host filesystem or rebuilding any guest artifact.

The [retained inventory](eve-recovery-initramfs.json) finds 1,418 entries and no
kernel module files, `/lib/modules` contents, or `modprobe`/`insmod` paths. The
archive SHA-256 is
`d4a5c36d2848e35d28f27ca61d860bc8eae36720557affc2d8baee1e617a98fc`.
Original init-script hashes are included for provenance. This proves absence
from that archive; it does not claim that no later recovery path could mount
ROOT-A or invoke a loader from another filesystem.

The packaging boundary is now a regression gate in
`vmm/tests/test_eve_initramfs_modules.py`: the hash-pinned recovery initramfs
must continue to report no module or module-loader paths, while the separate
ROOT-A inventory must continue to report `CONFIG_DRM_VIRTIO_GPU=m` and the
`virtio-gpu.ko` payload. This prevents a host-side VirtIO change from being
mistaken for early guest driver availability.

Reproduce from the repository root:

```powershell
python vmm/tools/inspect_eve_initramfs.py images/eve-kern-a-vmlinuz
```

## Failed diagnostic and its limit

A separate, explicitly developmental boot added `rdinit=/bin/sh` and attempted
read-only serial shell queries. It printed `Warning: unable to open an initial
console`, the shell exited, and the kernel panicked. No query results were
obtained. The host's deadline exit 0 does not make that a successful guest boot.
The command and log remain in `logs/eve-virtio-shell-command.json` and
`logs/eve-virtio-shell.log`; this diagnostic is not a normal boot regression.

The kernel configuration packaged in original ROOT-A says
`# CONFIG_SERIAL_8250 is not set`, consistent with the missing userspace UART
console. Early printk output alone is insufficient evidence of a usable serial
TTY. That packaged configuration is not presented as a separately extracted
configuration from the recovery kernel itself.

## Next integration step

Follow-up: [Eve writable-target and optional Cr50 IRQ investigation](eve-tpm-polling.md)
records the failed firmware finalization, verified copied partitions, original
installed-kernel TPM probe, and remaining userspace/module-loading boundary.
The observations below describe the preceding read-only diagnostic.

After the native suite finished, a separate diagnostic directly loaded the
original KERN-B installed-system kernel and used its original dm-verity table
against recovery ROOT-A. `%U` was bound to the recovery KERN-A partition GUID
so `PARTNROFF=1` identifies that ROOT-A. This is an explicit diagnostic binding,
not firmware/GPT selection of an installed kernel. Original root hash, salt
and verity configuration were retained, with existing serial diagnostics and
the reduced host CPU profile; no custom initramfs or `rdinit` was used.

The [diagnostic manifest](eve-installed-kernel-diagnostic.json) records the exact
command, binding, kernel/image hashes and log hash. The trace contains:

```
device-mapper: verity: sha256 using implementation "sha256-ni"
VFS: Mounted root (ext2 filesystem) readonly on device 254:0.
Run /sbin/init as init process
```

Original startup then attempted STATE writes, rejected by the intentionally
read-only NVMe attachment. It reported buffer I/O errors, failed `tune2fs`, and
an incompatible journal/commit mount configuration. No GPU command or DRIVER_OK
was observed. The 20-second host deadline returned 0; this is not successful
normal initialization, a completed installation, serial login or graphics.
Image and kernel hashes were checked before and after and remained unchanged.

Provision a separate writable Eve installation target with a suitable STATE
partition and original root/kernel contents, then continue normal userspace
initialization and validate actual loading of its existing VirtIO GPU module.
Do not add a module to the recovery initramfs to bypass the packaging boundary.
Then exercise the first GPU command and implement real 2D resources, memory
transfer and scanout.

No original GPU driver or desktop milestone is complete. The missing physical
AMD register evidence is irrelevant to this particular virtual-device path.

## Validation

The full native Windows suite passed (process exit 0, final success marker in
`logs/native-suite-virtio-route.log`, companion `.exit` contains 0). Both fresh
Gumboz boot logs again show original init, dm-verity, TPM readiness and serial
login. STRAP0 and ASF01 explicit-stop regressions passed. The generated DSDT
check and the initramfs inspector passed; wrong-kernel and malformed-archive
rejection checks also passed. The intentional red route test and failed shell
experiment above are recorded separately from passing compatibility tests.
