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
Next establish the exact packaged Mesa/kernel-supported GPU profile, and
diagnose the original recovery `awk` failure before attempting installation.
Retain Link's components and unsupported accesses as a distinct profile.

No runtime model changed in this investigation. Therefore the full Windows
suite was not repeated; the last full passing suite is
`logs/native-suite-ivb-gtt-bus.log`, including both preserved Gumboz serial-login
paths and STRAP0/ASF01 stop checks. This new evidence is bounded original-guest
execution, not functioning Intel graphics, DRM availability or graphical login.
