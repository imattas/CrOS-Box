# Original Link kernel: loader probe, not AHCI integration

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
