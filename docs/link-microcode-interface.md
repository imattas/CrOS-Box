# Link Intel initialization: microcode signature interface

## Host register API alternative: IA32_MISC_ENABLE

The separate WHP register identifier `WHvX64RegisterMsrIa32MiscEnable`
(000020A0h in Windows SDK 10.0.26100.0) suggested another possible route for
the earlier 1A0h dependency. The documented
[get](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvgetvirtualprocessorregisters)
and [set](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvsetvirtualprocessorregisters)
APIs operate on virtual processor state; the identifier's presence alone does
not establish support on the current host.

`vmm/tools/whp_misc_register_probe.c` tests this route in two fresh partitions.
Each first sets and reads RIP=1234h as a positive API control, then attempts a
read, a synthetic write, and a second read of the candidate register. The
synthetic write operands are zero and bit 22 alone, not physical Link snapshots.
Both controls succeed. All six candidate calls return `c0350005`. No failed
read buffer is presented as a register value. The aggregate process exit is 1,
preserving a failed capability test rather than calling rejection a pass.

Reproduction (compile succeeded with warnings as errors):

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror vmm/tools/whp_misc_register_probe.c -lwinhvplatform -o vmm/build/whp-misc-register-probe.exe
python -c "import subprocess; r=subprocess.run(['vmm/build/whp-misc-register-probe.exe'], timeout=10); raise SystemExit(r.returncode)"
```

Output and exit status are preserved in `logs/whp-misc-register.log` and
`logs/whp-misc-register.exit`. This rules out direct host-API storage through
this register identifier on the tested host. It does not test a complete
Intel profile, establish guest MSR semantics, or resolve the separate 8Bh
write-observation problem. No production device model changed, so the full
Windows suite was not rerun for this standalone experiment. The next CPU work
must use the existing explicit emulation path for 1A0h and establish a sound
8Bh interception mechanism; it must not depend on this unavailable API route.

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

## Address-specific execute breakpoint (2026-11-20)

`vmm/tools/whp_msr_breakpoint_probe.c` independently tests DR0/DR7 rather
than TF. Two fresh partitions run the same synthetic MOV/MOV/MOV/POPFD/WRMSR/HLT
stream. TF is clear initially and after POPFD. DR0 points to WRMSR at offset
10h; DR7 is 400h in the disabled control and 401h in the enabled case.
The [WHP register API](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvvirtualprocessordatatypes)
exposes these debug registers; actual execution, not identifier availability,
establishes this observation.

| Case | Exit | RIP | DR6 |
| --- | --- | --- | --- |
| Disabled | HLT | 13h (after HLT) | FFFF0FF0h |
| Enabled | Debug exception, vector 1 | 10h (before WRMSR) | FFFF0FF1h |

The probe checks consumed stack flags, clear TF, ECX=8Bh, EDX:EAX equal to
the synthetic operand 12345678_00000000h, and unchanged instruction bytes.
It never resumes the intercepted write, supplies a register result, or loads
microcode. Both cases passed with process exit 0. This establishes a bounded
diagnostic mechanism that survives this POPFD sequence. It does not establish
transparent interception: guest debug-register ownership, resume-flag behavior,
other execution modes, and guest debug exceptions are not virtualized by this
probe. There are only address-specific breakpoints, not a general MSR filter.

Reproduce from the repository root:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror vmm/tools/whp_msr_breakpoint_probe.c -lwinhvplatform -o vmm/build/whp-msr-breakpoint-probe.exe
if ($LASTEXITCODE -ne 0) { throw 'Compilation failed' }
python -c "import subprocess; raise SystemExit(subprocess.run(['vmm/build/whp-msr-breakpoint-probe.exe'], timeout=10).returncode)"
```

Output is retained in `logs/whp-msr-breakpoint.log` and `.exit`. The next
potential use is observing a known original callback instruction, with its
surrounding CPU and memory dependencies established separately. No original
Intel callback or Link kernel boot was executed here. This standalone probe
changes no production device model; the full Windows suite was not rerun.

## Original kernel signature-write boundary (2026-11-20)

`python vmm/tools/probe_link_signature.py` compiles and runs the standalone
`whp_link_signature_probe.c` with a ten-second execution timeout. It verifies
the original KERN-B and decompressed ELF hashes, resolves exactly one PT_LOAD
mapping for page FFFFFFFF8154D000h, and checks the original instruction bytes.
The entire original page is mapped read/execute at its original virtual address
through synthetic four-level page tables. No guest bytes are changed.

The deliberately isolated entry is FFFFFFFF8154D23Bh, inside the Intel early
callback, not its entry point. Four original instructions load EDI=8Bh, clear
EAX, copy EDI to ECX, and copy EAX to EDX. The execute breakpoint stops at
FFFFFFFF8154D246h before WRMSR. The observed vector is 1, DR6 is FFFF0FF1h,
ECX is 8Bh, and EDX:EAX is zero. TF remains clear. The probe checks those
conditions and the unchanged mapped page before reporting success.

Compilation with warnings as errors and execution both succeeded (exit 0).
`logs/link-signature-breakpoint.json` records source, executable, kernel, ELF
and page hashes, compile command, scope and output; the wrapper invalidates
that report before work and checks inputs again after execution. The adjacent
`.log` contains the execution output.

This demonstrates observation of the actual original instruction boundary in
long mode. It does not demonstrate the preceding MISC_ENABLE operations, vendor
dispatch, full Intel callback, or a boot. The host CPU identity is unchanged;
no register return value or MSR completion is supplied. Debug-register ownership
still needs resolution for any general runtime interception mechanism. No
production device behavior changed and the full Windows suite was not rerun.

## Original Intel callback entry and first native fault (2026-11-20)

The same wrapper now also starts the original callback at
FFFFFFFF8154D1B0h with synthetic data/stack pages. CPU-info byte 0 is 6 and
byte 2 is 3Ah, exactly the fields tested by the checked original prefix;
this is a diagnostic input, not CPUID-derived guest initialization or a complete
cpuinfo structure. The first instructions save three registers on the stack,
test those fields, and select the IA32_MISC_ENABLE read at FFFFFFFF8154D1CCh.

With the execute breakpoint disabled, WHP exits with vector 13, valid error
code zero, ECX=1A0h, and RIP at that RDMSR. The probe verifies that RSP moved
by 24 bytes and the original code page remains unchanged. No exception is
resumed, MSR serviced, or vendor identity overridden. This run establishes the
first native failure from the actual callback entry, independently of the
earlier isolated signature-write slice.

Both cases compiled and passed their expected-boundary checks. Their results
are recorded together in `logs/link-signature-breakpoint.json`, with the entry
case's output also in `logs/link-intel-callback-entry.log`. A passing diagnostic
means the native fault was reproduced, not that Intel initialization succeeded.
Resolving it still requires an evidence-backed MISC_ENABLE state and behavior;
injecting a convenient snapshot would not establish a coherent Intel profile.
The probe changes no production behavior, and no full-suite rerun was needed.
