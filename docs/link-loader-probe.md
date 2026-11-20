# Original Link kernel: loader probe, not AHCI integration

Current CPU attribution: the [same-VP identity investigation](link-cpu-identity.md)
confirms that this loader diagnostic exposes an AMD CPU to the original Link
kernel. HWCR is reached through that CPU path, not an attached Intel profile.
Do not treat AMD HWCR emulation as a prerequisite for implementing Intel Link.

## Recovery image is not the normal installed-root layout

### Original installer establishes the target mapping

Read-only extraction from the pinned Link image confirms the mapping in
Google's own `/usr/sbin/chromeos-install`, lines 625-638:

| Installed destination | Original recovery source |
| --- | --- |
| KERN-A and KERN-B | KERN-B |
| ROOT-A and ROOT-B | ROOT-A |

The original `/usr/sbin/write_gpt.sh`, lines 33-75, creates 32,768-sector
kernel slots and 4,194,304-sector root slots. Its initial kernel attributes
set A to priority 15, tries 15, successful 0; B to priority 0, tries 15,
successful 0. These are pre-postinstall values, not final boot eligibility.
The file-image branch initially creates 14,503,969 sectors and uses a
4,194,304-sector STATE partition. The block-device branch sizes STATE from the
device capacity, rounded down to a multiple of 4,096 sectors. Do not treat the
file-image branch as a complete policy for a guest-visible disk.

The installer also prepares STATE and, unless explicitly skipped, invokes the
destination `/postinst` (lines 745-781). That symlink names
`usr/sbin/chromeos-postinst`; the wrapper establishes bind mounts and invokes
`/usr/bin/cros_installer postinst` in a chroot. This work has not executed that
sequence. Copying the four kernel/root partitions is not equivalent to a
successful original installation or completed firmware/GPT postinstall state.

`link-installer-source-inventory.json` pins the full recovery-image hash,
source root partition and six extracted installer artifacts. Extraction used
`dissect.extfs.ExtFS` with `RangeStream` bounded to the CRC-validated ROOT-A
partition, opening the recovery image only as `rb`. The full image hash was
rechecked against `577740062673923b63e03558171863ef8c17ea4194dd69f835a54126c8f48571`.
Artifacts are preserved under `logs/link-original-*`; none were executed or
modified. This establishes the source mapping for a future original installer
run, while CPU initialization and runtime AHCI attachment remain prerequisites.

The read-only `vmm/tools/inspect_link_root.py` audit validates both GPT copies,
extracts the actual KERN-B configuration and resolves its kernel-relative root
reference by GPT entry index. On the preserved Link recovery image:

| Input | Observed value |
| --- | --- |
| KERN-B | Entry 4, GUID `3b77e4b6-beb5-274f-a568-3fd0ce8c9ba0` |
| Original payload and hashtree reference | `PARTUUID=%U/PARTNROFF=1` |
| Referenced ROOT-B | Entry 5, 4,096 sectors |
| Required verity payload | 2,539,520 sectors |
| Original hash-tree start | Sector 2,539,520 within the referenced partition |

Thus simply resolving `%U` to KERN-B's GUID on this recovery image cannot
produce a valid normal root mount: both payload and hash-tree start exceed
ROOT-B. The larger ROOT-A is not the partition named by that reference.
This is a separate input-layout obstacle after CPU and controller integration.
The normal-boot target needs a correctly installed kernel/root pair; do not
silently redirect the original verity arguments to a different partition.

Reproduce without modifying either image or guest configuration:

```powershell
python vmm/tools/inspect_link_root.py images/chromeos_10895.78.0_link_recovery_stable-channel_mp-v5.bin
python vmm/tests/test_link_root_binding.py
```

The audit prints JSON to stdout; a zero process exit means the audit completed,
not that the bounds passed. `logs/link-root-binding.json` preserves this result.
Three tests pass, including rejection of redirected/ambiguous configuration and
a synthetic sufficient-capacity case that still does not claim a mount.
The tests are registered in the native Windows suite. Only these focused tests
were rerun for this host-tool change; no virtual device or guest was changed.
This checks minimum bounds, not the complete hash-tree size, root contents,
kernel signatures, GPT boot eligibility or firmware-selected boot.

## Storage-boundary recheck at d065fe2

On 2026-11-20 UTC, the original Link kernel was rerun for 12 seconds using
the saved prerequisite-probe command, with a separate 25-second host timeout.
The host process exited 0 at its configured guest time limit; this is not a
successful guest boot. The original kernel SHA-256 remained
`c774d88b666f65c9bb4e3076069eaddea70438cfaa1aee87c57cd5e67169e105`.
The executable SHA-256 was
`f92de5345280e1076e4a0c08e6ad65c4a8d88eab9c38a9caeec89e53ba05e9c4`.
The exact command, hashes, timestamp and outcome are preserved in
`logs/link-storage-boundary-recheck.json`; its matching `.log` contains output.

Kernel decompression completed. The captured stack again contains
`C0010015h` and `ffffffff8154d8ab`, consistent with the previously diagnosed
early AMD HWCR fault. This run captures the stopped stack, not a new exception
exit trace. It supplies no AHCI transactions or evidence for L1, L2 or L3.

The runtime executable still has no AHCI attachment: `windows.c` does not
instantiate the controller and the executable link line in
`build-windows.ps1` does not include its device models. This diagnostic attaches
no disk and retains the unresolved original `%U` GUID placeholder. It must not
be described as a storage integration test, even though the component suite
now covers transfer modes and multiple-sector PIO.

Before a meaningful original-driver transaction capture, provide a coherent
CPU initialization path and attach the PCI-visible AHCI model to the runtime.
Then record controller binding separately from IDENTIFY and actual GPT reads.
Root mounting additionally requires the selected kernel partition's GUID,
the corresponding original disk/root partition and its original verity table.
Do not infer any of those gates from host exit zero or component tests.
No guest or device behavior changed in this recheck; the prior full-suite
result remains `logs/native-suite-ahci-multiple.log` with exit 0.

## HWCR source applicability audit — 2026-11-19

The saved initial WHP CPUID sample is not a Picasso CPU profile. Decoding
leaf 1 EAX `00a60f12` gives family 19h, model 61h, stepping 2. The sample
`logs/whp-initial-cpuid.json` has SHA-256
`1ec223a74fa1006816c60deaa4a723dffc07c3d29fb9fb915d6ac62ae40c0563`.
This is the previously measured VP identity, not a newly executed guest probe.

The locally preserved AMD 55772-A1 revision 3.08 is for family 17h model 20h
A1. Its HWCR table gives reset `0000000001000010h`, including read-only
TscFreqSel=1, and writable controls affecting other architectural behavior.
That table must not be imported as a family-19h runtime snapshot. Reset values
also do not by themselves establish the state at an OS firmware handoff.

The matching-family/model source candidate is AMD document 56713, revision
3.05, for family 19h model 61h revision B1:
[AMD archive](https://www.amd.com/content/dam/amd/en/documents/processor-tech-docs/programmer-references/56713-B1_3_05.zip).
The web fetcher recognized application/zip but could not render it. A native
curl request with a 40-second deadline received zero bytes and exited 28.
At that point the contents, stepping applicability and HWCR fields were
unverified. The retrieval below supersedes that source-availability limitation.

### Retrieved matching-family source

The official archive was successfully retrieved with curl_cffi using its Chrome
TLS profile after native curl and WSL curl failed. HTTP status was 200 and the
archive contains `56713-B1_3.05.pdf` and `README.txt`. The PDF identifies itself
as AMD 56713 revision 3.05, dated March 8, 2023, with 491 pages. Archive, PDF,
extracted-text and CPUID-sample hashes and client versions are recorded in
`docs/amd-hwcr-source-inventory.json`. The PDF SHA-256 is
`f79d1a937d86ec310e47599a25f1c1d21e5969fca6c69f0dfebfe2b9d68c05f1`.

Pages 201–202 define HWCR reset as `0000000001000010h`. Bit 24 is read-only
and selects the P0-based TSC rate. Unlike the preserved family-17h table, bit 4
is error-on-write-zero, not freely writable. Bit 35 controls CPUID faulting
outside SMM at nonzero CPL; bit 33 controls SMM page configuration locking,
faults on write-one outside SMM, and clears on RSM. The remaining fields
include counter locks, boost/clock controls, PCI-config IO faults, machine-check
write access, address wrapping, MONITOR/MWAIT behavior, and SMM locking.

This makes a generic storage-only HWCR implementation insufficient: field
effects must agree with CPU execution. Page 188 also documents virtualization
TSC scaling, so bit 24 alone does not establish the guest-visible frequency.
Page 68 leaves base model and stepping variable; it does not independently
establish that the observed stepping 2 is revision B1. Those scope limitations
remain explicit. No runtime value is selected by this research.

The pinned original `downloads/link-cpu-amd.c`, `bsp_init_amd`, checks the
constant-TSC feature and family/model, performs RDMSR, and warns if bit 24 is
clear. Thus the immediate failure is the inaccessible MSR, not a guest check
requiring bit 24 to equal one. Suppressing the feature or returning a value
just to avoid that warning would not establish an architectural model.

Next CPU work: check stepping coverage using the now-pinned manual and revision evidence,
map readable fields and their effects to the actual virtual CPU/TSC behavior,
and preserve explicit stops for unimplemented writes. Existing interception
evidence establishes transport availability only. No HWCR handler, CPUID
override or new Link boot result was added by this audit. Full regressions
remain those of f4b9875; this documentation-only audit requires no device run.

### WHP clock observation

`vmm/tools/whp_tsc_probe.c` queries the documented
[capability API](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvgetcapability)
and [partition-property API](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvgetpartitionproperty)
for ProcessorClockFrequency. Both return 4,192,040,625 Hz on this run. The
standalone probe then executes native guest RDTSC followed by HLT twice, with
100 ms of host sleep between observations. Each run is bracketed by QPC;
both exits must be HLT at the exact end of the three-byte instruction stream.
No guest timestamp is supplied or replaced by the probe.

The observed TSC delta was 425,878,530 ticks. QPC bracketing gives a rate
interval of approximately 4,190,534,072–4,192,555,501 Hz, containing the reported
partition rate. The bounds retain VM entry/exit uncertainty. This is a short
consistency observation, not independent frequency calibration: QPC can itself
be backed by TSC, and this test establishes neither behavior across migration
or power changes nor the guest P0 relationship. It does not authorize copying
the physical HWCR register or establish all effects of its documented reset state.

Reproduce by compiling with `clang -std=c17 -O2 -Wall -Wextra -Werror
vmm/tools/whp_tsc_probe.c -lwinhvplatform -o vmm/build/whp-tsc-probe.exe`, then
run with an external ten-second timeout. Logs are `logs/whp-tsc-probe.log`
and `.exit` (0). Exit zero means the observation completed; an out-of-bounds
property is reported rather than hidden or reclassified as matching. This
standalone tool changes no production device or original guest; no full suite
was rerun and no Link storage gate was crossed.

### HWCR-dependent instruction observations

`vmm/tools/whp_hwcr_dependencies_probe.c` executes six independent CPL0
protected-mode cases in fresh WHP partitions. It enables exception exits for
vectors 6 and 13, sets flat code/data segments, maps the MONITOR operand,
and uses zero wait hints and extension controls. Each case is run in its own
process with a three-second external timeout. No HWCR read is serviced and no
guest code is patched. Results are in `logs/whp-hwcr-dependencies.json`:

| Instruction | Result |
| --- | --- |
| MONITOR, MWAIT, MONITORX, MWAITX | #UD at the instruction, RIP 0 |
| INVD, WBINVD | Native execution reaches HLT, RIP 3 |

All six partitions reported CPUID signature 00A60F12, MONITOR=0 and
MwaitExtended=0. No case timed out. Process exit 0 means the outcome was
classified at the expected instruction boundary, not that the instruction
is implemented by CrOS-Box or matches the whole physical CPU contract.

AMD 56713 pages 69 and 88 describe the feature bits' relationship to HWCR;
pages 201–202 describe MonMwaitDis and INVDWBINVD. Separate CPUID mask
registers also exist, so cleared feature bits alone do not establish HWCR's
stored value. The observed #UD results constrain any future model that exposes
these controls. The cache-instruction tests do not observe dirty-line eviction
or distinguish INVD-to-WBINVD conversion from another accepted implementation.
They must not be cited as proof of cache semantics or as authorization to
silently acknowledge changing that control.

Compile with `clang -std=c17 -O2 -Wall -Wextra -Werror
vmm/tools/whp_hwcr_dependencies_probe.c -lwinhvplatform -o
vmm/build/whp-hwcr-dependencies-probe.exe`, then run once for each named
instruction under a process timeout. This is a standalone backend experiment;
production CPU/device code and original images remain unchanged. No full
device suite was rerun and Link's early HWCR exception remains unresolved.

## Recheck after PIO output integration

At source commit `bd76e51`, the same bounded original-kernel diagnostic again
reached `Booting the kernel.` and then its 12-second deadline. The saved frame
still contains vector 13, error 0, RIP `ffffffff8154d8ab`, and RCX `c0010015`.
This reproduces the CPU-initialization prerequisite failure; it does not
provide any AHCI transactions. Exact invocation, executable hash, timestamp,
source revision and output hash are recorded in
`logs/link-storage-prerequisite-current.json`, with output in
`logs/link-storage-prerequisite-current.log`.

The existing harness still has no attached AHCI controller or disk, and its
original `%U` placeholder remains unresolved. Thus this is a prerequisite
probe, not the requested controller/disk/root integration test. Host exit 0
only reports completion of the diagnostic deadline. L1, L2 and L3 remain
unachieved. Adding ATA commands alone cannot resolve these prerequisites.

The completed device regression result is
`logs/native-suite-ahci-pio-write.log` with `.exit` equal to 0. That result
validates the tested components and existing regressions, not Link storage
discovery. This diagnostic recheck changes no device or guest software and
does not constitute a new full-suite run.

## Storage integration prerequisite recheck — 2026-11-19

At source commit `a11a00e`, reran the preserved original Link KERN-B kernel
using the existing bounded `--debug-stack` command. The exact arguments,
timestamp, executable/kernel hashes and log hash are in
`logs/link-storage-prerequisite-probe.json`; output is in the corresponding
`.log`. No disk or persistent state was attached, and `%U` remains unresolved.
This is a prerequisite diagnostic, not an AHCI integration attempt.

The kernel again decompressed and entered its early exception handler. The
saved frame contains vector 13, error 0, fault RIP `ffffffff8154d8ab` and RCX
`c0010015`, matching the previously correlated AMD HWCR RDMSR below. The host
process returned 0 because the configured 12-second deadline completed; that
exit code does not mean the guest booted successfully.

There is a separate integration prerequisite: the executable link command in
`vmm/build-windows.ps1` does not include the AHCI components, and
`vmm/src/windows.c` does not attach a PCI-visible AHCI controller. Therefore
this run cannot establish controller binding, disk discovery or root mounting,
nor supply the requested first AHCI transactions. The internal command/FIS
engine tests are not a substitute for that attachment.

Before expanding commands based on purported guest demand, establish a coherent
Link CPU execution path and connect the AHCI controller's PCI/MMIO, DMA and
interrupt interfaces. Then capture actual guest transactions, implement the
required device discovery/reset/IDENTIFY behavior, and evaluate separately:

1. Original kernel AHCI driver binding.
2. Original kernel disk identification and partition-table reads.
3. Original dm-verity root mount and normal userspace initialization.

All three gates remain unachieved. The prior full Windows regression run in
`logs/native-suite-ahci-engine.log` has exit 0; the additional focused engine
coverage in `logs/ahci-engine-reviewed.log` also has exit 0. This recheck changes
no device implementation or guest software and does not claim a new full-suite
run or a new compatibility milestone.

On 2026-11-18, ran the preserved KERN-B kernel on the existing Gumboz development
harness, with no disk, target, flash or TPM state attached. This is deliberately
not a Link hardware profile. The original command line was retained except for
serial/early-console output; its `%U` placeholder remains unresolved.

Kernel SHA-256:
`c774d88b666f65c9bb4e3076069eaddea70438cfaa1aee87c57cd5e67169e105`.
Exact command and scope: `logs/link-existing-harness-probe.json`.

Before the fix, execution stopped at `0x100010` after one VM exit. The preserved
kernel bytes there are `8e d8` (load DS); the preceding instruction loads selector
`0x18` into EAX. The Windows loader supplied cached segments with different
selectors and no corresponding guest GDT. Log: `logs/link-existing-harness-probe.log`.

The [Linux 32-bit boot protocol](https://www.kernel.org/doc/html/latest/arch/x86/boot.html#bit-boot-protocol)
requires flat code/data descriptors at selectors `0x10`/`0x18`, a loaded GDT,
matching segments, interrupts disabled and zeroed EBP/EDI/EBX. The fix installs
the GDT at `0x30000`, immediately beyond the bounded command-line area, and sets
the Windows virtual processor's GDTR and entry registers accordingly. It does
not set KEEP_SEGMENTS to avoid the reload and does not patch guest bytes.

Repeating the same command now prints decompression, ELF parsing, relocation
completion and `Booting the kernel.` It then reaches the 12-second deadline.
Log and executable hash: `logs/link-gdt-probe.log` and `.json`.
No PCI enumeration, AHCI binding, disk discovery or root mount was observed.

The permanent `test_link_loader.py` checks this exact original-kernel entry path,
with a bounded run and no writable attachments. Component tests check the guest
GDT bytes. These are loader evidence only. Next work is early kernel execution
and a separately identified AHCI attachment capable of recording real guest
transactions; fabricating a controller response would not satisfy that gate.

Validation: full native Windows suite exited 0 on 2026-11-18, including the
original Link loader test and existing Gumboz installed-system regressions.
Log: `logs/native-suite-link-gdt.log`. The GDT component assertion failed before
the fix, and the original Link probe reproduced the pre-fix segment-load stop.

## Post-entry stop identified

A follow-up run adds `nokaslr` solely to stabilize diagnostic addresses; guest
bytes are unchanged. `logs/link-nokaslr-probe.json` records the command. The stop
is at `ffffffff818d5196`, following HLT in the early-exception handler. It is not
an observed root-device wait. The original compressed kernel contains a gzip
stream at offset 13945. Decompression yields an ELF of 14717604 bytes, SHA-256
`e9720b9eeec1e7776f5563ab174fafa3c94b39836b5a2cd50f13b7370ae318f6`,
preserved as `logs/link-original-vmlinux.elf` for instruction correlation.

The opt-in Windows `--debug-stack` diagnostic reads RSP, CR2, CR3 and up to 32
stack qwords after execution stops. Each virtual address is translated through
WHP and bounded in guest RAM; translation failure ends the dump. It does not
advance RIP, modify registers, substitute memory, or attach storage. It is off
by default. Logs can contain guest stack data and are intended for explicit
diagnostic use.

`logs/link-stack-probe.log` records vector 13 and error 0 in the saved frame,
fault RIP `ffffffff8154d8ab`, with saved RCX `c0010015`. Original ELF disassembly
at the fault RIP is `0f 32` (RDMSR), preceded by loading `c0010015` into ECX.
The original kernel therefore faults while reading AMD HWCR.

Pinned [AMD CPU source](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/4e8877d9fb53d62ccb8f1be73f3d11452f6fb495/arch/x86/kernel/cpu/amd.c),
function `bsp_init_amd`, reads this MSR under its constant-TSC/family checks and
examines bit 24. Downloaded bytes: `downloads/link-cpu-amd.c`, SHA-256
`db213ca1629d0152c3ed1065a64a24f94b0d8754d0a7d1ad1536ca5e1a4cd8ab`.
This is execution of an AMD CPU path in the existing harness, not Intel Link
platform behavior or an AHCI transaction.

The expanded native WHP MSR capability probe executes read and write intercepts
for `c0010015` successfully (`logs/link-hwcr-capability.log`). That proves an
interception mechanism is available; it establishes neither a correct register
value nor the semantics of writes. No HWCR emulation, CPUID masking or fabricated
success was added. Next work must establish a coherent CPU/profile contract for
the Link diagnostic, rather than mistaking this stop for a storage dependency.

The already-pinned physical Link board-status log identifies an Intel i5-3427U,
family 6/model 3Ah/stepping 9, signature `306a9`, with replacement firmware and
microcode 1Bh. Provenance is in `link-pci-evidence.json`. This is a starting point
for CPU-profile research, not a full CPUID leaf dump or authorization to expose
Intel features that the host backend cannot implement consistently.

## Initial WHP CPU inventory and validation

On 2026-11-19, `vmm/tools/whp_cpuid_probe.c` queried twelve selected leaf/subleaf
pairs on a fresh one-processor WHP partition with no overrides and no guest
execution. It uses Microsoft's
[WHvGetVirtualProcessorCpuidOutput API](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvgetvirtualprocessorcpuidoutput),
which reports virtual-processor-visible results. This is an initial-state sample,
not an exhaustive CPUID profile or a physical-host CPUID dump.

`logs/whp-initial-cpuid.json` reports vendor `AuthenticAMD`, leaf-1 EAX
`00a60f12`, and leaf `80000007` EDX `00000100`. This independently supports the
observed AMD initialization path. It does not establish a usable Intel profile
or justify changing only the vendor string.

Reproduce with native clang:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror vmm/tools/whp_cpuid_probe.c -lwinhvplatform -o vmm/build/whp-cpuid-probe.exe
vmm/build/whp-cpuid-probe.exe
```

The two earlier validation runs were interrupted and have no completion result.
The final run completed on 2026-11-19 with exit 0, preserved in
`logs/native-suite-link-exception-final.log` and its `.exit` file. It includes
the HWCR interception probe and original Link loader regression. The separate
CPUID utility compiled with warnings as errors, exited 0, and produced parseable
JSON. Guest software and the CPU's exposed identity remain unchanged.

## Intel early-initialization interception experiment

The pinned kernel's [intel.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/4e8877d9fb53d62ccb8f1be73f3d11452f6fb495/arch/x86/kernel/cpu/intel.c)
provides a concrete prerequisite for a proposed family 6/model 3Ah profile.
`early_init_intel` reads IA32_MISC_ENABLE (1A0h), conditionally clears the
CPUID-limit bit, writes zero to IA32_BIOS_SIGN_ID (8Bh), serializes with CPUID,
and reads the microcode revision. These are distinct behaviors, not two
registers that can safely return arbitrary constants. Intel documents the
[CPUID/microcode-signature relationship](https://www.intel.com/content/www/us/en/developer/articles/technical/software-security-guidance/best-practices/microcode-update-guidance.html).

Downloaded original source SHA-256:

- `downloads/link-cpu-intel.c`: `f049b62bbfe94196493fbdd18af13e8fd40f5616e066efb4bb4b982648db49c7`
- `downloads/link-cpu-common.c`: `2a323028c0213704c6eb767cfa9bd0c5bdd3f770d9a01f35ecbb7237bf2ca18c`

On 2026-11-19 a standalone variant of the existing MSR capability test added
1A0h and 8Bh to its index list. Both explicit action entries were accepted by
property setup but rejected by `WHvSetupPartition` with `0xc0350006`.
The unknown-register control and HWCR read/write interceptions still executed.
Artifacts: `logs/link-intel-msr-capability.c` and
`logs/link-intel-msr-capability.log`; compile and execution both exited 0.
The probe's success means it classified capability, not that those registers
were available. No guest image, runtime CPU profile or device model changed.

Reproduce this isolated experiment from the repository root:

```powershell
$probeSource = Get-Content -Raw vmm/tests/test_whp_msr_actions.c
$probeSource = $probeSource.Replace('0xdeadbeef,0x250','0xdeadbeef,0x1a0,0x8b,0x250')
Set-Content -LiteralPath logs/link-intel-msr-capability.c -Value $probeSource
clang -std=c17 -O2 -Wall -Wextra -Werror logs/link-intel-msr-capability.c -lwinhvplatform -o vmm/build/link-intel-msr-capability.exe
if ($LASTEXITCODE -ne 0) { throw 'Capability probe compilation failed' }
vmm/build/link-intel-msr-capability.exe
```

This result rules out this particular per-MSR interception route on the tested
host. It does **not** prove that WHP's built-in MSR behavior is unsuitable or
that every other exit configuration fails. A next experiment must observe
default read/write/exception behavior and its relationship to CPUID before
deciding whether a coherent Intel profile can be implemented. Merely changing
the vendor string is insufficient. The first AHCI transaction and all three
Link storage gates remain unobserved; the previous full-suite result remains
the latest device-model validation, not a validation of an Intel CPU profile.

## Default MSR execution and dedicated read exits

`vmm/tools/whp_msr_behavior_probe.c` executes isolated 32-bit protected-mode,
CPL0 instruction sequences in fresh WHP partitions. It intercepts #GP/#UD for
observation, uses a two-second execution deadline, and never services an MSR
exit or resumes a fault. There are no disks, Google images or CPUID overrides.
This measures backend behavior, not Link guest integration.

Microsoft's [partition-property definitions](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvpartitionpropertydatatypes)
provide a separate `X64MsrExitBitmap` with `MiscEnableMsrRead` and
`McUpdatePatchLevelMsrRead`. The probe tests both unset and set. Results on this
host, 2026-11-19 (`logs/link-msr-default-behavior.log`):

| Operation | Default | Dedicated read bitmap enabled |
| --- | --- | --- |
| 1A0h RDMSR / zero WRMSR | #GP(0) at instruction | Same #GP(0) |
| 8Bh RDMSR | EDX:EAX = 00000000:ffffffff | Read MSR exit at instruction |
| 8Bh zero WRMSR | Reaches HLT | Reaches HLT |
| 8Bh zero WRMSR, CPUID(1), RDMSR | Reaches HLT; 00000000:ffffffff | Exits at final RDMSR, offset 0Eh |
| C0010015h / DEADBEEFh reads and zero writes | #GP(0) | #GP(0) |

The final sequence reloads ECX with 8Bh after CPUID. All completed cases require
HLT at the expected end of the sequence; exception and MSR exits are checked
for their type/address/direction. The first experiment exposed an incorrect
probe expectation that HLT RIP points at HLT; observed WHP RIP points after it.
That assertion was corrected before the final successful run. No exception
was bypassed to obtain these results.

Reproduce:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror vmm/tools/whp_msr_behavior_probe.c -lwinhvplatform -o vmm/build/whp-msr-behavior-probe.exe
if ($LASTEXITCODE -ne 0) { throw 'Behavior probe compilation failed' }
vmm/build/whp-msr-behavior-probe.exe
```

Both compile and final execution exited 0. A supported 8Bh read interception
mechanism is now demonstrated despite the earlier action-list rejection.
1A0h remains faulting under both tested configurations. Its guest-visible
implementation would require an evidence-backed register model and a deliberate
handling path (potentially narrowly decoded #GP emulation), with unrelated
exceptions preserved. These tests do not establish Intel microcode state or
justify presenting the observed AMD-host values as physical Link values.
No runtime device change was made and no new Link storage gate was crossed.


## Native CPUID privilege observation (2026-11-19)

The original Link failure remains the HWCR RDMSR before AHCI discovery. A new
standalone probe constrains another HWCR-dependent behavior rather than
supplying a guessed register value. AMD 56713 revision 3.05, page 201,
`CpuidFltEn` bit 35 specifies a CPUID fault outside SMM at CPL greater than
zero when enabled (source provenance remains in
`amd-hwcr-source-inventory.json`). This does not resolve the manual's stepping
applicability or any other HWCR field.

`vmm/tools/whp_cpuid_privilege_probe.c` creates a fresh WHP partition for each
case, uses flat protected-mode segments at CPL0 or CPL3, and intercepts only
exceptions. It executes MOV EAX,1; CPUID; INT3, with no CPUID exit/result
substitution. A second variant inserts CLI before INT3 as a privilege control.
Flags start with IOPL0. CPUID's resulting EAX is compared to the partition API's
native leaf-1 signature; the exception must be at the exact next instruction.

| Native sequence | CPL | Observed termination |
| --- | --- | --- |
| CPUID; INT3 | 0 | INT3 exception at RIP 7, signature 00A60F12 |
| CPUID; INT3 | 3 | INT3 exception at RIP 7, signature 00A60F12 |
| CPUID; CLI; INT3 | 0 | INT3 exception at RIP 8 |
| CPUID; CLI; INT3 | 3 | #GP(0) at CLI, RIP 7 |

The CLI control confirms effective privilege enforcement in this fixture.
Native CPUID was available at CPL3 on this backend. A future coherent HWCR
model must preserve that behavior or implement the documented fault when its
control changes; it cannot advertise enabled CPUID faulting while letting the
same instruction execute. This observation is not a read of physical HWCR,
proof of a complete virtual CPU profile, or a successful original Link boot.

Reproduction: compile with `clang -std=c17 -O2 -Wall -Wextra -Werror
vmm/tools/whp_cpuid_privilege_probe.c -lwinhvplatform -o
vmm/build/whp-cpuid-privilege-probe.exe`. Run the executable with arguments
`0 cpuid`, `3 cpuid`, `0 cli`, and `3 cli`, each under an external ten-second
process timeout. All four classified cases returned 0. The preserved report
`logs/whp-cpuid-privilege.json` includes the probe source hash, timestamp and
exact output/return codes. The initial observation identified INT3's WHP exit
RIP as the INT3 instruction; the final probe checks that exact boundary.

No original images or production device code changed. The full native suite
was not rerun for this isolated probe; `native-suite-ahci-pci-receive` at
`81a2bbb` remains the latest complete device-model validation. The hardware
identity search produced no new authoritative stepping-to-B1 mapping, and
no such mapping was inferred from motherboard screenshots.

## Current storage boundary and published cache contract

On 2026-11-20 UTC, the unchanged original kernel was rerun at source HEAD
`ac13c4d`, using the preserved diagnostic command with a 12-second guest limit
and a 25-second host timeout. `logs/link-storage-boundary-current.json` records
the exact arguments, executable/kernel/log hashes and result. The stopped stack
again contains `00000000c0010015` and `ffffffff8154d8ab`. This is consistent
with the previously diagnosed HWCR fault, not a newly intercepted exception.
The process exited 0 at its deadline. No disk was attached, the original `%U`
placeholder remains unresolved, and the runtime has no AHCI attachment. All
three storage gates remain unobserved. The separate original-loader regression
also passed (one test); its success means decompression and kernel entry only.

Microsoft's [Virtual MMU contract](https://learn.microsoft.com/en-us/virtualization/hyper-v-on-windows/tlfs/virtual-mmu)
provides new published evidence for the cache dependency: Hyper-V virtualizes
INVD to behave like WBINVD, but qualifies this with unspecified differences.
It therefore supports a conversion contract, not exact physical cache effects.
The same document makes support for cache-disable and non-leaf page-table cache
controls implementation-dependent. Neither instruction completion nor this
qualified contract establishes every memory/cache effect required by HWCR.
`whp-virtual-mmu-source-inventory.json` pins the retrieved page's hash and URL.

The remaining CPU evidence must be considered by behavior, not solved by copying
the manual's reset constant:

| Dependency | Evidence | Remaining limit |
| --- | --- | --- |
| INVD conversion (bit 4) | Published Hyper-V conversion contract; native instruction acceptance | Exact conversion qualifications/cache effects |
| TSC selection (bit 24) | Native RDTSC agrees with the reported partition clock over a short interval | Relationship to P0 and power-state transitions |
| CPUID faulting (bit 35) | Native CPUID executes at CPL3; CLI control faults | Writable fault-control implementation |
| MONITOR/MWAIT controls (bits 9/10) | Native feature bits absent and tested instructions fault | Consistent control state and changes |
| SMM, counter, IO-fault and other controls | AMD register definitions | Corresponding backend behavior and lifecycle |
| Source applicability | Family/model match | Independent stepping-2 to B1 mapping |

No runtime MSR value or write handler was added. A coherent CPU path and runtime
PCI/AHCI attachment are both prerequisites for an original-driver transaction
capture; the ATA component tests cannot substitute for either. Once those are
available, record driver binding, IDENTIFY, and GPT reads separately before
attempting the original installer/root mount. The full Windows suite was not
rerun for this evidence-only update; the verified exit-0 result remains
`logs/native-suite-ahci-pci-receive.log` at `81a2bbb`.

### Native P-state reads (2026-11-20 UTC)

The next experiment tested whether native WHP exposes a P0 definition that
could constrain the unresolved HWCR/TSC relationship. AMD 56713 revision 3.05,
pages 208-210, defines C0010061h (current limit), C0010062h (control),
C0010063h (status), and C0010064h-C001006Bh (P0-P7 definitions). These are
product/state-dependent definitions; no reset constant was inferred.

`whp_msr_behavior_probe --pstate-read` executes only RDMSR followed by HLT in
each fresh VP. It uses the existing exception observation path, with no MSR
exit bitmap, supplied values, power-control writes, guest images or disks.
Every one of the eleven reads produced #GP(0) at RIP 0. The output's zero
EAX/EDX values are fault-time register contents, **not MSR read results**.
`logs/whp-pstate-read.json` records exact output, source/executable hashes,
arguments and time. This rules out these native reads in the tested partition
configuration as a way to derive P0; it does not prove that every WHP
configuration has the same behavior or establish a virtual P-state model.

Reproduce with:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror vmm/tools/whp_msr_behavior_probe.c -lwinhvplatform -o vmm/build/whp-msr-behavior-probe.exe
if ($LASTEXITCODE -ne 0) { throw 'MSR probe compilation failed' }
python -c "import subprocess; subprocess.run(['vmm/build/whp-msr-behavior-probe.exe','--pstate-read'],check=True,timeout=15)"
```

Exit zero means the exits were classified, not that the MSRs were readable.
The no-argument probe retained all 22 prior cases. Invalid and extra arguments
returned 2 without executing a probe. The initial mode-specific assertion
failed before implementation (22 default cases instead of 11 reads); after
implementation, exact address/order/read-only checks passed. The full Windows
suite was not rerun because production device code did not change. No original
Link boot progress or storage milestone is claimed.

### Storage acceptance-gate recheck at c035bb3

The original Link kernel was rerun on 2026-11-20 at 05:23 UTC using the
existing diagnostic command, a 12-second guest deadline and a 25-second host
timeout. The kernel hash was checked before execution. Exact arguments and
kernel, executable and output hashes are recorded in
`logs/link-storage-boundary-recheck.json`; raw output is in the adjacent log.

Decompression and kernel entry completed. The deadline snapshot again contains
HWCR index `c0010015`, exception-vector value `d`, and the previously diagnosed
CPU-initialization address `ffffffff8154d8ab`. This corroborates the existing
CPU blocker; it is not a new direct MSR-exit capture. Exit zero denotes the
harness reaching its deadline, not successful guest initialization.

The production `windows.c` PCI/storage path still attaches NVMe, not AHCI.
This diagnostic attaches no disk and retains the unresolved original `%U`
placeholder. Consequently it cannot capture original-driver AHCI transactions.
Controller binding (L1), disk discovery/GPT reads (L2), and original verified
root mounting (L3) all remain unproven. A coherent CPU execution path and
PCI-visible AHCI runtime attachment precede the requested transaction trace.
Expanding ATA commands alone cannot resolve this boundary.

No guest or device implementation changed for this recheck. No full regression
suite was rerun; this is focused diagnostic evidence only.

### Current storage boundary verification at 9f9a2f8

At 2026-11-20T06:06:56.013601+00:00, the existing original-kernel diagnostic was
rerun with its 12-second guest deadline and a 25-second host timeout.
The kernel SHA-256 matched before and after execution. Exact arguments,
executable and output hashes are in `logs/link-storage-boundary-current.json`;
raw output is in `logs/link-storage-boundary-current.log`.

The kernel decompressed and entered. The deadline snapshot again contains
`c0010015` and `ffffffff8154d8ab`, consistent with the previously diagnosed
early CPU fault. These are snapshot observations, not a directly intercepted
MSR transaction. Harness exit zero means the deadline was reached.

This diagnostic has no disk attachment and leaves `%U` unresolved. The
production Windows runtime still dispatches storage through NVMe, without
AHCI attachment. No original-driver AHCI transactions were obtained; L1 driver
binding, L2 disk/GPT discovery and L3 original verified root mount remain
unproven. CPU initialization and runtime AHCI attachment are separate open
requirements. Further ATA command implementations alone cannot satisfy them.

The previously pending full Windows suite has a completed exit-zero result
in `logs/native-suite-firmware-mfence.exit`, with the final success marker in
the adjacent log. It is component/regression evidence, not Link boot evidence.
No device code changed in this verification, and the full suite was not rerun.

### Runtime attachment audit after firmware soft-reset work

`link-runtime-attachment-audit.json` pins the current runtime, HBA, PCI adapter,
PCS interface, original driver source, published board log and focused test
executable. Running `vmm/build/test-ahci-pci.exe` passed, including its expected
rejections for identity and combined Command/Status reads. This confirms the
component's current boundary; it does not establish PCI enumeration.

Windows storage dispatch remains NVMe-only. Attaching the AHCI adapter directly
would not yet provide an enumeratable Link controller: identity, Status and
capability discovery are unsupported. The optional MSI record points to 70h,
whose PM capability is not implemented. Publishing that chain without its
referenced capability would create an incomplete guest interface.

The HBA also deliberately models AHCI-only CAP.SAM=1 and GHC.AE fixed at one;
its header excludes treating it as a legacy-capable HM75 personality. The
published Link device ID 8086:1E03 appears in the original kernel's AHCI table,
but copying that identity does not supply the corresponding controller mode,
power, reset, Status or PCS/PHY ownership semantics. The existing PCS substate
requires its owner to invalidate and gate scheduled work on enable changes.

The next runtime deliverable therefore needs a coherent PCI/SATA personality
before Windows attachment, followed by actual guest driver binding. L1, L2 and
L3 remain unproven. No runtime device code changed for this audit, and no full
suite was rerun. The separate original-firmware path still stops at MSR 194h;
the chipset functional-text scan and original change-review messages supplied
no additional cold-entry MSR or CPU-reset-state evidence.

### Original-kernel check before further ATA expansion

The focused diagnostic at `6a4570d` was rerun on 2026-11-20. Exact arguments,
kernel/executable/output hashes and observations are preserved in
`logs/link-storage-integration-check.json`, with raw output in the adjacent log.
The original kernel hash matched before and after execution. Decompression and
kernel entry completed; the 12-second deadline snapshot again contained HWCR
index `c0010015` and fault address `ffffffff8154d8ab` at the previously diagnosed
stack offsets. This corroborates the early CPU fault, not a directly intercepted
MSR transaction. Exit zero indicates the diagnostic deadline, not boot success.

No AHCI transactions were captured. This run attaches no disk, retains the
unresolved `%U` placeholder, and uses the runtime whose storage attachment is
NVMe-only. L1 controller binding, L2 disk/GPT discovery, and L3 verified root
mount therefore remain unproven. CPU initialization and a coherent PCI-visible
AHCI runtime attachment are prerequisites to the requested original-driver
transaction trace; adding isolated ATA commands cannot resolve either one.
No guest/device code changed, and the full Windows suite was not rerun.

### Direct original-kernel unhandled-MSR diagnostic

`--trap-unhandled-msrs` is an opt-in kernel diagnostic. It enables WHP's
`X64MsrExit` with `UnhandledMsrs` in the MSR exit bitmap, records the first
unhandled access and stops with exit 1. It does not service that access,
advance RIP, or resume execution. Handled MSRs remain native; this is not a
trace of every MSR. Kernel exception interception remains disabled as before.
Picasso firmware's separate MSR/exception handling and normal kernel runs
without this flag retain their existing behavior. Non-kernel modes reject
the flag with exit 2 before opening guest artifacts.

The API structures are documented in Microsoft's
[partition property types](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvpartitionpropertydatatypes)
and [MSR access exit](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/msraccess).

`python vmm/tests/test_link_msr_stop.py` runs the pinned original Link kernel
with its original boot arguments plus serial diagnostics and `nokaslr`, without
disks. It captured a read of `c0010015` at `ffffffff8154d8ab`, with RAX `150041`
and RDX `ffffffff`. The final VP snapshot retained that RIP, and the process
exited 1 before the deadline. This is direct evidence of the unhandled access,
superseding the earlier stack-only inference. It neither supplies an HWCR
value nor establishes the correct emulation semantics.

The test also checks invalid boot-mode rejection and the original kernel hash
before/after the run. It failed against the old executable because the flag
was unknown, then passed after implementation. It is included in the Windows
suite. Exact arguments and artifact hashes are in `logs/link-msr-stop.json`,
and the adjacent log preserves the direct exit. These host-backend-specific
expectations diagnose the current CPU boundary; they are not a portable Link
CPU specification. L1/L2/L3 storage gates remain unproven.

The full Windows suite completed with exit 0 and its final success marker in
`logs/native-suite-link-msr-stop.log` (exit recorded in the adjacent `.exit`).
Both the existing default Link loader regression and the new diagnostic passed.
Read-only code review found no actionable defects. The suite confirms existing
regressions remain passing; it does not establish a Link root mount, desktop,
or original firmware handoff.

### Published WHP implementation policy audit

Microsoft OpenVMM was inspected at immutable commit
`5cf28492b31b760fbbcbb6640dbe2c402bd411ee`. Its
[WHP MSR handler](https://github.com/microsoft/openvmm/blob/5cf28492b31b760fbbcbb6640dbe2c402bd411ee/vmm_core/virt_whp/src/vp.rs)
includes `X86X_AMD_MSR_HW_CFG` in an AMD-compatible read arm that returns zero
and a write arm that returns success without retaining the value. Its
[register definition](https://github.com/microsoft/openvmm/blob/5cf28492b31b760fbbcbb6640dbe2c402bd411ee/vm/x86/x86defs/src/lib.rs)
maps that symbol to `c0010015`. Unhandled accesses otherwise inject a general
protection fault.

This is evidence of another VMM's compatibility policy, not a WHP guarantee of
physical HWCR contents or field effects. It supplies no model of the writable
register's lifecycle. Copying that behavior would violate this project's
no-fake-success requirement, so the direct stop remains. Exact retrieved source
hashes and this decision are in `whp-hwcr-implementation-audit.json`. The source
audit changed no device behavior and required no new full-suite run. It does not
advance Link boot or establish any storage gate.

The subsequent [AHCI mode-control implementation](ahci-mode-control.md) adds
an explicit switchable subset, so the earlier fixed-AE-only attachment audit
is historical on that point. Default construction remains AHCI-only. Legacy
IDE execution, the complete PCI personality and Windows AHCI attachment remain
unfinished; the original-kernel HWCR boundary is unchanged.
