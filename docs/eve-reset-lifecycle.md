# Eve guest reset lifecycle evidence

## Evidence correction: prior KBL guest traces are not authoritative

The previous Kaby Lake PCI model returned `0x0300` at config offset `0x50`
while describing it as an 8 MiB GGTT. That interpretation was wrong. The
pinned Eve i915 source decodes GGMS from bits 7:6 and GMS from bits 15:8, so
`0x0300` means GMS=3 and GGMS=0 (zero-sized GGTT). Every downstream Eve KBL
guest observation below that synthetic read—including forcewake, PVINFO,
fuse, reset, PAT, ioremap, and MMIO progression—used an invalid platform state
and must be treated as historical debugging only. It does not demonstrate
those interfaces or guest progression on a coherent Eve profile.

The current Eve KBL path accepts the source-backed PCI identity/class fields,
then explicitly stops when the unverified 16-bit GGC field at `0x50` is read.
No original-driver initialization beyond that point is currently established.
The correct GGC value remains unknown; do not substitute a plausible value.

This note distinguishes the shared port-`0x64` reset mechanism from the guest
conditions that trigger it. The reset handler remains unchanged.

## VirtIO diagnostic path

The original VirtIO module probe uses an intentionally bounded diagnostic
command with `init=/bin/sh -c ...`. In the preserved
`logs/eve-original-modprobe.log`, the root filesystem mounts, PID 1 runs
`/sbin/modprobe`, and the kernel reports:

```
Kernel panic - not syncing: Attempted to kill init! exitcode=0x00000100
CPU: 0 PID: 1 Comm: modprobe
Reset-port write: port=0x64 width=1 value=0xfe
```

The reset therefore follows PID 1 termination and kernel panic handling, not a
VirtIO GPU completion. The module-probe command, image, and log hash are
preserved in `logs/eve-virtio-driver.json` (`log_sha256`:
`ca7cb590b05aaf6c54770f936de55555ff168fdd77ac5bb238f01c4036d7a42d`).

## Historical Kaby Lake inferred path (invalidated by the GGC correction)

The unchanged Eve guest with `--kbl-gpu-eve-inferred` reaches idle `GEN6_GDRST`
completion, writes the documented private-PAT state, and then emits:

```
Reset-port write: port=0x64 width=1 value=0xfe
Diagnostic platform reset 1: recreating hardware and direct kernel boot
```

The surrounding trace contains no `Kernel panic`, `Attempted to kill init`, or
PID-1 exit message. A second reset follows the same i915 initialization path
before the bounded time limit. This is evidence of a guest-issued system reset
after an unresolved later i915 transition, not evidence that CrOS-Box should
suppress or reinterpret the reset. The test remains a driver-progression
experiment; no DRM node or graphical login is claimed.

## Boot-argument difference

The VirtIO evidence intentionally starts a shell/modprobe diagnostic and waits
for a bounded interval. The KBL integration uses the recorded Eve recovery
kernel command line with the opt-in KBL GPU profile. These are different guest
lifecycle experiments, so identical reset-port bytes do not imply identical
causes. Future comparisons must record the full command line and classify PID-1
exit, kernel panic, driver reset, and normal reboot separately.

## Historical controlled PID-1 run (invalidated by the GGC correction)

An earlier controlled-run artifact used the wrong JSON argument index and is
not valid guest evidence: it passed the literal `--disk` token as the kernel
append string. It must not be used to classify the reset lifecycle.

The corrected 2026-12-01 run used the recorded append string at the proper
argument position, added `earlyprintk`, `drm.debug=0x1ff`,
`i915.verbose_state_checks=1`, and `initcall_debug`, and kept
`init=/sbin/init`. In this valid run the guest did **not** emit a PS/2 reset
request. Instead, i915 reported two `gen8_reset_engines` RCS reset timeouts,
`Failed to map the ggtt page table`, and `i915: probe ... failed with error
-12`. The kernel continued into userspace; the later stateful-mount writes
failed because the diagnostic disk is read-only, and the run reached its time
limit.

The complete corrected trace is `logs/eve-kbl-i915-debug-final-20261201.log`
with SHA-256
`3d2bd2ab32b352329ca35d73b264df943bf5219034ccd67a2459c02b2bfc1625`.
This is the current guest-side i915 evidence boundary. No reset suppression,
DRM completion, or graphical-login claim is made.

## Historical i915 call-path trace (invalidated by the GGC correction)

The corrected serial trace shows the actual initialization path:

```text
i915: Virtual GPU for Intel GVT-g detected
gen8_reset_engines: rcs'0 reset request timed out (twice)
Failed to map the ggtt page table
i915 probe ... failed with error -12
```

The pinned `eve-intel_ggtt.c` explains the mapping failure path: Gen8+ computes
the GGTT page-table physical address as `BAR0 + pci_resource_len(BAR0) / 2`,
then calls `ioremap_nocache()` for the selected GGTT size before creating the
scratch PTE. The pinned register/source evidence defines the combined 16-MiB
BAR and upper-half GGTT window, while CrOS-Box's component model exposes the
same BAR-relative window through `gen9_gtt_window`. The guest trace contains no
successful upper-half mapping transaction, so the remaining question is the
WHP guest-visible resource/mapping contract, not a missing arbitrary register
value. The two RCS timeout conditions are likewise unresolved; no completion
bit is fabricated.

The later read-only stateful-disk errors are independent of this GPU boundary.

## PAT-to-reset source correlation

The pinned Eve register header names GPA offsets `0x40e0` and `0x40e4` as
`GEN8_PRIVATE_PAT_LO` and `GEN8_PRIVATE_PAT_HI`. The pinned `intel_ggtt.c`
invokes `setup_private_pat()` during Gen8+ GGTT initialization and again while
restoring GGTT state after reset. The two guest values (`0x000a0907` and
`0x3b2b1b0b`) are therefore normal private-PAT programming, not a reset
command. The available source does not connect those writes to a PS/2 reset or
define a later guest reboot decision; the trace shows additional GT-mode and
status polling between PAT programming and port `0x64`/`0xfe`.

Accordingly, the PAT writes are classified as a completed initialization step,
not the cause of the reset. The later i915 transition remains unresolved and
the real guest reset request remains the stopping boundary.

## Post-PAT GT/status sequence

The trace after PAT programming matches source-defined Gen9 discovery and
workaround accesses:

| Offset | Source symbol | Role | Evidence status |
| --- | --- | --- | --- |
| `0xa26c` | `CTC_MODE` | timestamp/crystal-clock source selection | 32-bit read consumed by `intel_device_info.c` |
| `0x120010` | `HSW_EDRAM_CAP` | optional eDRAM capability | 32-bit read; zero means no eDRAM |
| `0x9134` | `GEN9_EU_DISABLE(0)` | fused EU-disable mask | 32-bit read; board fuse state remains profile-dependent |
| `0x2098` | `HWSTAM` | ring interrupt status mask | 32-bit state/mask write; no completion implied |
| `0x4094` | `GEN8_RING_FAULT_REG` | ring fault status | 32-bit idle/no-fault read |
| `0x2024` | `PGTBL_ER` | page-table error status | 32-bit status read/clear |
| `0x2064` | `IPEIR_I965` | instruction-pointer error status | 32-bit status read |
| `0x20b0` | `EIR` | error status | 32-bit status read |
| `0x20d0` | `GEN6_GT_MODE` | masked GT workaround command/state | upper-half mask selects low-half bits |

The pinned source establishes these widths and roles, but does not show a reset
or power transition at the point where the guest later emits `0x64`/`0xfe`.
EU-disable and display/fuse inputs are board state; the status reads and
`GEN6_GT_MODE` writes are ordinary initialization/workaround operations. No
source-backed causal link from this sequence to the PS/2 reset was found, so
the reset boundary remains explicit.

## Historical WHP BAR/GGTT mapping audit (invalidated by the GGC correction)

The WHP runtime uses the emulator memory-exit callback for the KBL BAR; it does
not call `WHvMapGpaRange` for the MMIO BAR. The audit records the guest-visible
BAR contract at profile setup and logs every intercepted GPA in the upper GGTT
half (`BAR0 + 0x800000`). For the current profile:

| Item | Value |
| --- | --- |
| BAR0 base | `0xd0000000` |
| BAR0 length | `0x01000000` (16 MiB) |
| GGTT upper-half base | `0xd0800000` |
| GGTT backing length | `0x00800000` (8 MiB) |
| Required permissions | read/write |
| Required granularity | 4 KiB |

`kbl_gpu_pci_validate_ggtt_mapping()` checks BAR alignment, supported 2/4/8
MiB GGTT sizes, page alignment, read/write permissions, exact upper-half base,
and containment within BAR0. Undersized, misaligned, or read-only mappings fail
without changing device state. This validates the contract only; it does not
install or widen a WHP mapping. The guest still stops at the i915 GGTT
`ioremap` boundary until a real WHP mapping transaction is observed.

The valid WHP run recorded on 2026-12-01 in
`logs/eve-kbl-whp-ggtt-audit-20261201.log` (SHA-256
`e17ce99a6a17e25123b68488055438518d3cca71f2af04532449f61762673787`) printed
the valid contract at startup, then reached the same two RCS reset timeouts and
`Failed to map the ggtt page table` / probe error `-12`. No upper-window GPA
request was observed before i915's `ioremap` failure, so no guest-visible
mapping change is justified.

## Historical platform resource diagnostics (invalidated by the GGC correction)

The guest-visible platform map from the same trace was compared with the
GGTT range `0xd0000000-0xd07fffff`:

| Guest evidence | Observation |
| --- | --- |
| E820 usable RAM | `0x00000000-0x0009fbff` and `0x00100000-0x1fffffff` |
| E820 overlap with BAR/GGTT | none; RAM ends at `0x20000000` |
| ACPI PCI root `_CRS` window | `[mem 0x20000000-0xfebfffff]`, contains BAR0 and GGTT |
| MTRR/PAT | MTRRs disabled; kernel reports the standard PAT table |
| PCI BAR resource | `0xd0000000-0xd0ffffff`, 64-bit, non-prefetchable |
| Memory decode | command bit 1 enabled before i915 GGTT setup |

The emulator startup audit also reports `ram-overlap=no` with 512 MiB guest
RAM. Therefore the current evidence rules out a RAM collision and shows that
ACPI's broad PCI root window covers the range. It does not prove that a
specific E820 reservation or cache-type entry was installed for the BAR; no
such reservation is fabricated. The remaining failure is the platform's
`ioremap_nocache()` path after these prerequisites, with no upper-window GPA
request observed.

## GGTT size discovery boundary

The pinned Gen8+ `gen8_get_total_gtt_size()` source decodes GGMS from bits 7:6
of `BDW_GMCH_CTRL`/`SNB_GMCH_CTRL`: field 0 means a zero-size GGTT; fields 1,
2, and 3 select 2, 4, and 8 MiB. GMS is a different field at bits 15:8. The
KBL model previously returned `0x0300` and incorrectly treated bits 9:8 as
GGMS. That word actually sets GMS=3 and GGMS=0 under the guest's decoder.

The historical run `logs/eve-kbl-ggms-audit-20261201.log` (SHA-256
`7e7a51ea1ff3c7b34581315057f473280252bdbbc43f176ec723d6cdd712f53c`) records
the model's synthetic `0x0300`, followed by `Failed to map the ggtt page
table`. It did not read physical hardware, and it cannot rule out zero GGTT
size or explain the later mapping error. That earlier conclusion is withdrawn.
The guest-visible KBL config read at `0x50` now stops explicitly. The internal
8 MiB GGTT window remains a component layout backed by Intel PRM evidence; it
does not establish the firmware-programmed GGC word.

The remaining requirement is an exact Eve GGC read or matching firmware source
trace that establishes GMS, GGMS, and lock state. No replacement value is
exposed until that evidence is available.

## Historical x86 `ioremap` branch audit (invalidated by the GGC correction)

The exact pinned kernel source tree is not present in the repository, so no
guest binary or kernel source was modified. The standard x86 implementation
has four relevant failure classes after the caller computes
`phys_addr = 0xd0800000` and `size = 0x00800000`: invalid/overflowing range,
vmalloc-area allocation failure, page-table installation failure, and cache
memtype reservation failure. The trace rules out zero size, address overflow,
RAM overlap, and PCI `_CRS` rejection, but does not identify which of the
remaining branches returned `NULL`.

An unmodified diagnostic run added the documented boot options
`ignore_loglevel dyndbg="file arch/x86/mm/ioremap.c +p"`. The kernel emitted no
`ioremap.c` dynamic-debug lines while retaining the same `-12` result, so no
cache, vmalloc, or page-table behavior is changed speculatively. The next
authoritative step is obtaining the matching Eve kernel source/config or a
kernel-supported tracepoint for the `ioremap` return path.

## Historical public ChromiumOS source correlation (invalidated by the GGC correction)

The public ChromiumOS kernel tag
`v6.6.143` provides the matching base implementation at
`arch/x86/mm/ioremap.c`. In `__ioremap_caller()` the invalid-physical-address
branch prints `ioremap: invalid physical address`, and the cache-type branch
prints `ioremap memtype_reserve failed` or `ioremap error ...`. Neither message
appears in the Eve trace. The remaining silent returns are:

1. `get_vm_area_caller(size, VM_IOREMAP, caller)` returning `NULL`;
2. `memtype_kernel_map_sync()` failing; or
3. `ioremap_page_range()` failing and reaching the common cleanup path.

This source-level correlation is the strongest available result without the
exact Eve build's symbols/configuration. It identifies the next diagnostic
boundary but does not justify changing BAR geometry, ACPI, PAT, or WHP mapping
behavior.

The public source also confirms why the existing trace cannot distinguish the
three silent branches: `get_vm_area_caller()` failure, `memtype_kernel_map_sync()`
failure, and `ioremap_page_range()` failure all converge on the same cleanup
return with no branch-specific printk. A temporary ftrace/dynamic-debug boot
configuration is not usable on this image because the attempted
`arch/x86/mm/ioremap.c` dynamic-debug filter produced no records. No production
configuration or device behavior was changed.

## Historical symbol/configuration inventory (invalidated by the GGC correction)

The local Eve artifacts contain `eve-kern-a-vmlinuz` and `eve-kern-b-vmlinuz`,
but no matching `vmlinux`, `System.map`, DWARF data, kernel source tree, or
embedded build configuration that identifies the exact x86 `ioremap` branch.
The pinned files under `downloads/` cover the i915 driver and register
definitions, not the architecture memory-management implementation. This is
therefore a genuine evidence boundary; the KBL guest path remains paused at
`ioremap_nocache()` rather than changing BAR, ACPI, PAT, or WHP behavior.
