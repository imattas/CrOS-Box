# Link Intel initialization: microcode signature interface

2026-11-19. This is backend evidence, not an implemented Intel CPU profile.
Original Link kernel source `early_init_intel`, pinned in
[the CPU contract](link-cpu-contract.md), writes zero to MSR 8Bh, executes
`sync_core()`/CPUID, then reads the upper 32-bit revision. This occurs after its
first IA32_MISC_ENABLE read, before the desired AHCI integration.

## Architectural evidence

The pinned Intel volume 4, 335592-072US, table 2-2, printed pages 2-6/2-7,
defines IA32_BIOS_SIGN_ID. Bits 31:0 are reserved; bits 63:32 report the update
signature after CPUID.01H. It recommends preloading zero and defines a retained
zero after CPUID as no microcode update loaded. This edition labels the register
RO despite describing the preload write. A [later Intel edition](https://cdrdv2-public.intel.com/835765/335592-sdm-vol-4.pdf)
labels it R/W. Neither label is sufficient justification to implement arbitrary
writes as ignored or to invent an installed microcode revision.

The original published Link observation has revision 1Bh; the separate Dell
same-CPU report has 13h. Copying either number would not execute that update or
establish equivalent CPU behavior. No such number has been introduced into the
runtime. The backend observation below is not evidence of Intel microcode.

## Direction-specific action experiment

`vmm/tools/whp_intel_msr_actions_probe.c` creates independent fresh WHP
partitions for read-only, write-only and combined action-list interception.
The non-intercepted direction uses ArchitectureDefault, never IgnoreWriteReadZero.
It executes actual RDMSR/WRMSR only when setup succeeds, then checks index,
direction and RIP of the resulting MSR exit. It never services the instruction.

| Index | Read-only | Write-only | Combined read/write |
| --- | --- | --- | --- |
| DEADBEEFh control | Actual read exit | Actual write exit | Both actual exits |
| 1A0h | Setup rejects `c0350006` | Same | Same |
| 8Bh | Setup rejects `c0350006` | Same | Same |

All twelve cases ran. Property setters accept each request; failure occurs at
WHvSetupPartition. The aggregate exit is 1, intentionally preserving the failed
configurations. This rules out direction splitting as a solution through this
action-list mechanism on this host. It does not prove every interception
mechanism or future WHP version incapable.

## Native write/read experiment

The existing `whp_msr_behavior_probe.c` now additionally executes:

1. Write `12345678_00000000h` to 8Bh, then read it without intervening CPUID.
2. Write that value, execute CPUID.01H, then read 8Bh.

This is a synthetic write operand, not a claimed loaded microcode revision.
Both complete natively and return EDX=0/EAX=FFFFFFFFh, the same result as the
initial read and zero-write/CPUID/read sequence. With the dedicated
McUpdatePatchLevelMsrRead bitmap enabled, the read exits at the expected RIP;
neither write exits. The script's exit 0 means all outcomes were classified,
not that Intel signature semantics passed.

The observed native behavior does not preserve the supplied high-word value
through the intervening read. Whether all nonzero write behavior should match
that of this Intel model is not established by these experiments. A read hook
alone does not provide an observable write transition for a custom model.

## Reproduction and scope

Compile both tools with `clang -std=c17 -O2 -Wall -Wextra -Werror` and link
`-lwinhvplatform`. Run the action probe with an external ten-second process
timeout and the behavior probe with a thirty-second timeout. The latter also
has a two-second per-VP execution deadline.

- Action tool/output: `vmm/build/whp-intel-msr-actions-probe.exe`,
  `logs/whp-intel-msr-actions.log`, `.exit` (1).
- Behavior tool/output: `vmm/build/whp-msr-behavior-probe.exe`,
  `logs/link-msr-signature-behavior.log`, `.exit` (0).

Both tools compiled cleanly and all cases completed. No original images,
production CPU configuration, guest binaries or persistent VM state changed.
The full Windows suite was not rerun for these standalone experiments; the
latest validated suite remains `native-suite-xsave` at e0ac52c.

Before runtime integration, establish the exact supported signature-register
contract and how writes will be observed or handled. Keep unavailable
transitions explicit. Do not substitute a hard-coded physical revision for an
implemented state machine, or describe a diagnostic CPU identity as a complete
Link platform.

## Single-step observation experiment (2026-11-19)

`vmm/tools/whp_msr_step_probe.c` tests a different mechanism from the rejected
MSR action lists: TF with intercepted debug exceptions. Microsoft's
[exception-exit contract](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/virtualprocessorexception)
documents the exception context and required ExceptionExit enable. The probe
enables vectors 1, 6 and 13, then executes a synthetic 32-bit protected-mode
instruction stream in a fresh partition. It does not service an MSR or run an
original kernel.

With TF set, three actual MOV instructions produce vector-1 exits at offsets
5, 10 and 15. At offset 15 the next instruction is WRMSR and the observed
registers contain ECX=8Bh, EDX=12345678h and EAX=0. This case stops there,
before the write. The high word is a synthetic operand, not a microcode revision.

A second fresh partition inserts POPFD before WRMSR, with stack flags=2.
POPFD produces one final vector-1 exit at offset 16 with TF cleared. Resuming
unchanged reaches HLT at offset 19 after the native-handled WRMSR, without
another debug exit. The tool checks these exact boundaries, exit reasons and
operand values; an unexpected result fails classification.

This establishes a usable diagnostic boundary for the tested straight-line
stream, not transparent interception of arbitrary guest MSRs. The guest can
change TF; forcibly restoring it would require preserving guest-visible flag
semantics, debug exceptions and instruction-specific suppression behavior.
No such machinery has been implemented or validated. Neither case establishes
Intel signature-register semantics or advances Link's storage discovery gates.

Reproduce with `clang -std=c17 -O2 -Wall -Wextra -Werror
vmm/tools/whp_msr_step_probe.c -lwinhvplatform -o
vmm/build/whp-msr-step-probe.exe`, then run the executable with an external
ten-second timeout. The two cases compiled cleanly and classified successfully
(exit 0); output is `logs/whp-msr-step.log`, exit status
`logs/whp-msr-step.exit`. Production device/backend code is unchanged. The
existing full-suite result remains `native-suite-ahci-pci` at `730c03d`; this
standalone probe was run separately and is not part of that suite.
