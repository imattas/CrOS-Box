# Native firmware CPU interpreter

WHP on this host refuses interception of fixed MTRRs, MTRRdefType, and SYS_CFG.
CrOS-Box now has a separate, partial software CPU interpreter for executing the
original firmware instructions with CPU state under the device model's control.
It is written in C and builds as a native Windows executable. It does not use
WHP, QEMU, a Linux runtime, patched guest instructions, or a replacement bootblock.

## Current verified checkpoint

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File vmm/build-windows.ps1
python vmm/tools/extract_picasso_bootblock.py
vmm/build/firmware-cpu.exe images/gumboz-stock-bootblock.bin
```

The runner loads the original 65,536-byte bootblock at `0x02030000`, establishes
the same diagnostic x86 entry used by the WHP loader, and executes 181 steps
(including individual repeated-store iterations).
It emits POST `01`, `10`, `A0`, and `A2`, loads the original GDT at `0x02030058`, sets CR0.PE,
and takes the original far jump into the flat 32-bit code segment. Its checkpoint
is CS `0008`, base zero, limit `ffffffff`, D/B=1, CR0 `60000011`.

It also executes the original MMX timestamp-save sequence, CR4 update, and
repeated stores that clear BSS, stack alignment, and nested calls into cache setup
and the flag-stack ID-bit toggle used for CPU-feature detection. Execution then
stops, without advancing CPU state, at unsupported `CPUID` bytes `0f a2`,
address `0x020304d3`.
Exit code 2 means a diagnostic CPU stop, not successful firmware boot.
A 100,000-step budget bounds the runner; the
regression suite also imposes a process timeout. The test pins the original
bootblock SHA-256 and checks its file bytes remain unchanged.

## Implementation boundary

`x86_firmware.c` keeps general registers, flags, CR0/CR3/CR4, segment hidden state,
GDTR, IDTR, and MMX/x87 aliased register state explicit. It implements the reset near jump, selected register
MOV/ALU/shift instructions, CLI/CLD, immediate byte OUT, 16-bit descriptor-table
memory operands, and ring-zero GDT code/data segment loads. Register forms of
immediate ADD/OR/AND/SUB/XOR/CMP support byte/word/doubleword widths and signed
imm8 extension. PUSH/POP registers, immediate PUSH, near CALL, and near RET use
SS's stack-address width independently of the operand width. CALL checks its
destination before writing a return address; failed stack callbacks leave CPU
state unchanged. MOV memory operands and LEA now support 32-bit ModRM/SIB
addressing, including default SS selection for ESP/EBP bases and segment overrides.
Protected code-segment writes and accesses beyond segment limits are rejected.
Only readable code descriptors are currently supported. Descriptor bases,
limits, attributes, and far-jump targets come from guest bytes. Unsupported
addressing forms or operations fail rather than being ignored. CPU state is
committed only after the instruction succeeds. REP STOS commits one element per
step: a failed element leaves CPU state unchanged, while earlier completed writes
remain visible. RF remains set through unfinished iterations and clears when the
instruction completes. Zero counts perform no memory access. Descriptors requiring an
accessed-bit update remain unsupported; that write path has not been implemented.

Register MOVD implements the physical MMX/x87 alias, zero-extension of the
doubleword, the destination's exponent bits, tag-word validation, and TOP reset.
EM/TS and pending unmasked x87 exceptions stop execution; exception delivery is
not implemented. The `66`-prefixed XMM form and memory forms remain unsupported.
These state effects follow the
[MMX system-programming specification](https://www.intel.com/content/dam/support/us/en/documents/processors/pentium4/sb/25366821.pdf).
CR4 currently accepts only OSFXSR and TSD; the interpreter still supports only
ring zero. RDTSC reads an explicit clock callback. The runner supplies a virtual
1 GHz counter derived from elapsed Windows QueryPerformanceCounter time; it is
not a claim about the physical Chromebook's clock or a cycle-accurate CPU model.

This is not a complete x86 processor. Other MMX/SSE operations, other CR4 features,
TSC writes, CPUID, MSRs, other memory and stack instructions,
paging, interrupts, guest exception delivery,
privilege transitions, and many other instructions remain to be implemented.
Reserved/unsupported control-register configurations stop execution. Logical
operations choose zero for architecturally undefined AF; multibit shifts retain
undefined OF. Tests cover partial-register preservation, arithmetic flags,
descriptor decoding, failed-transition atomicity, and fetch/unsupported failures.
For XOR and SUB, 256 operand/width combinations also compare results and defined
flags against actual host x86 instruction execution, including overflow boundaries.
Another 1,200 comparisons cover immediate arithmetic/logical operations and CMP,
including signed imm8, partial-register preservation, and byte/word/dword flags.
PUSHF/POPF implement the real-mode/ring-zero writable flag masks; incoming RF,
VM, VIF, and VIP bits cannot be set through POPF. TF/NT states remain unsupported.
All 16 short conditional branches and their near 16/32-bit forms have 1,536
comparisons against host SETcc results. TEST register forms and accumulator XOR
are also covered, including the original firmware's ID-bit detection sequence.
Instruction semantics follow the AMD architecture manuals, including
[volume 3's system instructions](https://www.scs.stanford.edu/~zyedidia/docs/x86/amd-manual-v3.pdf).

The runner's zeroed register/RAM initialization is an explicit diagnostic setup,
not reproduction of the PSP or the full physical reset state. No PSP code,
firmware signature verification, TPM operation, or installed OS runs on this path.
The existing WHP boot path remains unchanged. The next execution work is
a documented virtual CPU profile for CPUID, then connecting MSRs to the AMD memory model.
Only actual execution beyond each checkpoint will establish further progress.
