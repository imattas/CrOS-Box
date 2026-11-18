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
the same diagnostic x86 entry used by the WHP loader, and executes 33 instructions.
It emits POST `01` and `10`, loads the original GDT at `0x02030058`, sets CR0.PE,
and takes the original far jump into the flat 32-bit code segment. Its checkpoint
is CS `0008`, base zero, limit `ffffffff`, D/B=1, CR0 `60000011`.

Execution then stops, without advancing CPU state, at unsupported `MOVD` bytes
`0f 6e c0`, address `0x02030092`. Exit code 2 means a diagnostic CPU stop, not
successful firmware boot. A 100,000-instruction budget bounds the runner; the
regression suite also imposes a process timeout. The test pins the original
bootblock SHA-256 and checks its file bytes remain unchanged.

## Implementation boundary

`x86_firmware.c` keeps general registers, flags, CR0/CR3, segment hidden state,
GDTR, and IDTR explicit. It implements the reset near jump, selected register
MOV/ALU/shift instructions, CLI/CLD, immediate byte OUT, 16-bit descriptor-table
memory operands, and ring-zero GDT code/data segment loads. Descriptor bases,
limits, attributes, and far-jump targets come from guest bytes. Unsupported
addressing forms or operations fail rather than being ignored. CPU state is
committed only after the instruction succeeds. Descriptors that would require
setting an accessed bit are currently refused because memory writes are absent.

This is not a complete x86 processor. MMX/SSE, CR4, TSC, MSRs, general memory
instructions, stack operations, paging, interrupts, guest exception delivery,
privilege transitions, and many other instructions remain to be implemented.
Reserved/unsupported control-register configurations stop execution. Logical
operations choose zero for architecturally undefined AF; multibit shifts retain
undefined OF. Tests cover partial-register preservation, arithmetic flags,
descriptor decoding, failed-transition atomicity, and fetch/unsupported failures.
For XOR and SUB, 256 operand/width combinations also compare results and defined
flags against actual host x86 instruction execution, including overflow boundaries.
Instruction semantics follow the AMD architecture manuals, including
[volume 3's system instructions](https://www.scs.stanford.edu/~zyedidia/docs/x86/amd-manual-v3.pdf).

The runner's zeroed register/RAM initialization is an explicit diagnostic setup,
not reproduction of the PSP or the full physical reset state. No PSP code,
firmware signature verification, TPM operation, or installed OS runs on this path.
The existing WHP boot path remains unchanged. The next execution work is MMX/TSC,
CR4, memory/stack instructions, and then connecting MSRs to the AMD memory model.
Only actual execution beyond each checkpoint will establish further progress.
