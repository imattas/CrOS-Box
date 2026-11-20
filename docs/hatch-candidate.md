# Hatch: original Intel-image execution candidate

On 2026-11-20, the i915 effort evaluated a newer original Google image because
Link's kernel remains blocked before graphics discovery on this AMD WHP host.
This is a separate compatibility investigation, not a replacement of Link's
Ivy Bridge hardware identity or a claim of faithful Hatch hardware emulation.

## Provenance and reproducibility

[Google's recovery catalog](https://dl.google.com/dl/edgedl/chromeos/recovery/recovery.conf)
selected `chromeos_16836.33.0_hatch_recovery_stable-channel_HatchMPKeys-v14.bin`
under ASUS Chromebook Flip C436FA, HWID pattern `^HELIOS-.*`. Its archive was
downloaded from the catalog's Google URL into `downloads/`, then that single
named image was extracted into `images/`. Both sizes matched the catalog.
The **archive** SHA-1 matched the published value; the image SHA-256 was
computed locally, not supplied by Google:

```
archive SHA-1:   12a939353adeae20a027b80065207f032b33e92c
archive SHA-256: d64fa7a70a4aee6a6404b8d3292499a4fc977dab0dff822e8cb4bc1e2a1a46ee
image SHA-256:   c7e35c901f70eee78ac5b05e8c2ab5238ad39d41d70a8524577dc21f285f3952
```

[Machine-readable evidence](hatch-candidate-evidence.json) records the catalog
hash and selected record, original kernel/partition hashes and boot arguments,
executable hash, exact commands, log hashes and graphics-library inventory.
Both GPT copies were validated with `inspect_installed.gpt`; kernels were
extracted with the existing `extract_kernel` helper. ROOT-A was inspected
read-only with `dissect.extfs`. No image or guest binary was patched.

Reproduction with the same local artifacts: load the JSON, verify its
`acquisition.image_sha256` against the named image and each `kernels` hash
against its extracted file. Execute `cpu_probe.command` and
`recovery_probe.command` with a subprocess timeout greater than their 12- and
20-second VM deadlines, retaining combined stdout/stderr. Their absolute paths
refer to this workspace and need relocation on another machine. Compare
behavioral observations, not timestamp-containing output hashes. Recovery's
`--disk` is read-only and neither command has `--target`, persistent TPM/NVRAM
or a GPU attachment. Do not run these commands as installation procedures.

The saved logs are `logs/hatch-kernel-cpu-probe.log` and
`logs/hatch-recovery-probe.log`. The recovery source image and both extracted
kernels were checked after execution. They remained unchanged. This acquisition
does not establish firmware signature enforcement or kernel rollback checks.

## Results and limits

The image has kernel `5.15.213-24747-ga4b7ca125cbd` and built-in i915.
`/usr/lib64/dri` is absent; assuming Link's Mesa packaging caused the first
inventory attempt to fail. Direct inspection instead found
`/usr/lib64/libgallium_dri.so` and `libvulkan_intel.so`. ELF dynamic-symbol
inspection of the Gallium library found one defined driver entry point:
`__driDriverGetExtensions_iris`. This is packaging evidence, not a successful
driver load or confirmation of the complete supported PCI-device set.

| Probe | Observed result | Not established |
| --- | --- | --- |
| Original KERN-B, no disk | CPU initialization proceeds to device-mapper storage wait; no unhandled-MSR stop | Root mount, userspace, normal installed boot |
| Original recovery KERN-A, read-only source NVMe | Original NVMe driver reads all 12 partitions; `/init` starts; frecon runs | Successful recovery/install, serial login, desktop |

Both probes kept `AuthenticAMD` and enabled `--trap-unhandled-msrs`; no Intel
CPUID identity or MSR responses were substituted. The kernel explicitly warns
that the CPU vendor is unknown and uses generic initialization. It also reports
MCE initialization failure and no microcode support for this CPU vendor. These
limitations prevent calling this a validated complete CPU/platform profile.

Recovery frecon reports no suitable DRM driver and runs headless. No GPU was
attached, so that result is expected and is not an i915 initialization failure.
BusyBox `awk` repeatedly segfaults at address 4. That is a real unresolved
userspace failure; neither its cause nor its applicability to physical hardware
is established. Both processes exit 0 at the requested deadline, which is a
diagnostic result, not a boot-success result.

KERN-B still references the adjacent ROOT-B through `%U/PARTNROFF=1`.
Recovery ROOT-B has only 4096 sectors, whereas its signed verity table describes
6144000 payload sectors. Do not substitute ROOT-A's identity to claim a normal
installed boot; actual installation to a separate target is still required.

## Engineering consequence

An original Intel ChromeOS kernel can execute past the old Link CPU barrier
on the available host. This provides a candidate for future i915 integration,
but not permission to combine Ivy Bridge registers with an Iris-era device ID.
Next establish the exact packaged Mesa/kernel-supported GPU profile. The
subsequent recovery investigation and installation attempts are recorded below.
Retain Link's components and unsupported accesses as a distinct profile.

### Recovery `awk` fault investigation

The [binary evidence](hatch-awk-evidence.json) pins decompression offsets and
hashes from the unchanged recovery kernel through its embedded initramfs to
`bin/busybox`. The logged fault maps to ELF offset 0x377b3. Immediately before
it, code loads the global pointer at 0x102c28 into r13, stores the new pointer
from rax into that same slot, then writes 0x8000 through the **old** r13 at
offset 4. The slot is in ELF BSS. The original bytes match the kernel's fault
dump. No guest instruction or register value was changed for this inspection.

An independent userspace check executed the extracted BusyBox with its original
dynamic loader, libc and libresolv under the existing Ubuntu WSL2 environment.
`echo control` exited 0 and printed `control`; `awk 'BEGIN { print 42 }' failed.
An independent shell wrapper confirmed `Segmentation fault` and status 139.
The exact commands and hashes are in the evidence JSON. This is a diagnostic
Linux execution of original files, not a replacement Linux VM backend.

The fault is therefore not confined to CrOS-Box or its ChromeOS kernel run.
This does not establish a particular compiler defect, source-level cause or
physical-board result. Changing CPU semantics to skip the fault would be
unjustified. An older original Intel recovery image is the next candidate;
Hatch is retained unchanged for investigation rather than patched.

### Diagnostic shell and installed userspace distinction

The original installed kernel's compressed `configs.ko.gz` was extracted and
hashed. It disables `CONFIG_CPU_SUP_AMD` and `CONFIG_SERIAL_8250`; those settings
corroborate the generic AMD initialization and lack of a normal serial-console
path. This is the installed config module, not an independently extracted
recovery config. Early serial printk does not establish an interactive tty.

A reduced-argument `rdinit=/bin/sh` experiment failed. The longer logged control
shows ChromeOS LSM rejecting shmem execution, followed by PID1 failure and
reboot. Restoring the original recovery argument set, while adding the explicit
development shell command, allowed the command to run without disabling LSM.
The distinction is material: this is not a normal boot or a security bypass
implemented in the emulator.

The successful command mounted original ROOT-A read-only and invoked its
original `/usr/bin/awk` to read `/etc/lsb-release`. It printed the Hatch release
and returned 0 through `/dev/kmsg`, captured by early serial printk. Thus the
initramfs BusyBox failure does not establish that the installed userspace's
awk is broken. Commands, hashes and results are in `hatch-awk-evidence.json`.

### Older Eve comparison

[Eve evidence](eve-candidate-evidence.json) records acquisition of the original
Google Pixelbook image 15886.44.0, archive SHA-1 validation, GPT/packaging
inspection, and a bounded original recovery-kernel probe. It contains kernel
5.4.275 and `iris_dri.so`, but stops at unhandled MSR read 0xc0010140 at
ffffffff8109ce42, before any NVMe command. Original pinned AMD initialization
source identifies that MSR as OSVW ID length and also contains later conditional
HWCR reads. Those later accesses were not executed by this probe. Eve is not a
demonstrated escape from the CPU dependency, and no MSR response was fabricated.

### Original installer attempt and explicit rollback

A new 64 GiB sparse file, `images/cros-box-hatch.img`, was created without
overwriting any existing image. The development recovery command mounted the
original source ROOT-A read-only, bound proc/sys/dev, and supplied temporary
runtime directories. It invoked the original `chromeos-install` with destination
`/dev/nvme1n1`, `--yes --target_bios secure`. Only that new file was writable;
no host disk or preserved Gumboz target was attached. This was a diagnostic
installer invocation, not normal recovery startup.

Both attempts returned installer status **1** after copying partitions. The
first log was partly rate-limited. The second used a dedicated persistent
`cros-box-hatch.img.nvram` and disabled only guest `/dev/kmsg` rate limiting to
retain diagnostics. It did not bypass the updater or change a guest binary.
The complete log establishes:

- Flash probing fails: no supported chipset is found.
- The updater sees the existing Gumboz development firmware identity, cannot
  match a Hatch model, and returns failure.
- Post-install rolls the GPT boot settings back and reports failure.
- It also reports a read-only filesystem error touching the install-completed
  marker through the source-stateful mount. The harness's stateful mount
  arrangement needs review independently of firmware compatibility.

[Installation evidence](hatch-install-evidence.json) preserves both exact host
commands, log hashes, installer statuses, the target GPT, and partition hashes.
Both GPT copies validate. Target KERN-A exactly matches source KERN-B, and
target ROOT-A exactly matches source ROOT-A. KERN-A attributes remain zero after
the original rollback. No slot was manually enabled and no firmware update
success was invented. The source image SHA-256 remains unchanged after both
attempts. The local target is a **failed installation artifact**, not a bootable
installed-system milestone.

This investigation changes the next action: define a coherent, evidence-backed
Hatch-compatible platform/firmware identity and flash contract before expecting
the original updater to accept installation. Do not relabel the current Gumboz
platform or the separate Ivy Bridge component as Hatch. The installer harness
also needs a correct writable target-stateful arrangement. Graphics remains
independently incomplete; no Intel DRM node, scanout or graphical login exists.

No runtime model changed in this investigation. Therefore the full Windows
suite was not repeated; the last full passing suite is
`logs/native-suite-ivb-gtt-bus.log`, including both preserved Gumboz serial-login
paths and STRAP0/ASF01 stop checks. This new evidence is bounded original-guest
execution, not functioning Intel graphics, DRM availability or graphical login.

### Follow-up: original root/init and TPM discovery

[Platform diagnostic evidence](hatch-platform-diagnostic-evidence.json) records
three subsequent probes, exact host commands, executable/log hashes where
captured, and the original Helios configuration and firmware archive inventory.

The postinstall-only retry mounted the new target's STATE writable at the
chroot stateful path. The read-only marker error disappeared, but the original
firmware updater still rejected the platform and postinstall rolled back with
status 1. Correcting that harness mount does not solve firmware compatibility.

An explicitly requested direct-loader diagnostic loaded the copied original
KERN-A despite its disabled GPT attributes (zero). Its kernel hash matches
source KERN-B. The original verity arguments resolved the kernel GUID to the
target partition, retaining PARTNROFF=1. The original kernel mounted its
BLAKE2b-256 verified root read-only and ran `/sbin/init`, without `rdinit` or a
custom initramfs. Startup reported `TPM not available` and rebooted repeatedly.
This demonstrates root/init execution, not successful installation, GPT kernel
selection, signature enforcement, serial login, or authentic firmware boot.

A separate 15-second development recovery-shell probe, with the persistent
software TPM attached, inspected sysfs and debugfs. The original kernel created
the AMDI0010 I2C bus and GOOG0005 child, but the child remained on
`devices_deferred` and `/sys/class/tpm` was empty. The installed Hatch config
disables `CONFIG_PINCTRL_AMD` while enabling Intel/Cannon Lake pinctrl. Current
ACPI wires Cr50's interrupt to the AMD0030 GPIO provider. This supports a missing
GPIO-provider dependency; it does not prove that later TPM operations would
succeed. Do not rename AMD0030 to an Intel HID without implementing the matching
hardware contract.

The original configuration selects Helios entry 14, `Google_Helios`, Hatch,
SKU 1, firmware 12672.28.0 and signing identity HATCHB/helios. Original AP/EC
archive hashes are recorded. These are identity/provenance evidence, not observed
register values or proof that this firmware executes on CrOS-Box.

Next platform work must establish the matching Intel TPM transport and interrupt
provider from original board sources, then implement and test that contract.
The [Helios transport investigation](helios-tpm-transport.md) establishes that
the public board source uses GSPI0, rather than the current AMD I2C/GPIO wiring,
and records the remaining source-to-binary and controller-model dependencies.
No Intel GPU was attached in these probes. No new device-model changes or full
Windows regression run accompany this diagnostic-only update.
