# Native firmware CPU interpreter

WHP on this host refuses interception of fixed MTRRs, MTRRdefType, and SYS_CFG.
CrOS-Box now has a separate, partial software CPU interpreter for executing the
original firmware instructions with CPU state under the device model's control.
It is written in C and builds as a native Windows executable. It does not use
WHP, QEMU, a Linux runtime, patched guest instructions, or a replacement bootblock.

## Current verified checkpoint

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-windows.ps1
python tools/extract_picasso_bootblock.py
build/firmware-cpu.exe images/gumboz-stock-bootblock.bin images/gumboz-stock-ap.bin
```

The runner loads the original 65,536-byte bootblock at `0x02030000`, establishes
the same diagnostic x86 entry used by the WHP loader, and executes 1326 steps
(including individual repeated-store iterations).
It emits POST `01`, `10`, `A0`, and `A2`, loads the original GDT at `0x02030058`, sets CR0.PE,
and takes the original far jump into the flat 32-bit code segment. Its checkpoint
is CS `0008`, base zero, limit `ffffffff`, D/B=1, CR0 `00000011` (caching enabled).

It also executes the original MMX timestamp-save sequence, CR4 update, and
repeated stores that clear BSS, stack alignment, and nested calls into cache setup
and the flag-stack ID-bit toggle used for CPU-feature detection. Original firmware
queries CPUID, extracts the 48-bit physical address width, and constructs its
high-address mask. It reads MTRRcap (`0xfe`) as `0x508`, stores the variable-range
count, and returns to the cache-initialization caller. It reads TOP_MEM as
`0x20000000`, SYS_CFG as `0x100000`, and MTRRdefType as zero. It executes both
WBINVD instructions, enables fixed-MTRR modification in SYS_CFG, and clears all
16 variable-MTRR registers using the original loop. The original range builder
then programs WB for the 512 MiB DRAM range and WP for the 16 MiB ROM range,
writes all fixed-MTRR banks, sets MTRRdefType to `0xc00`, writes SYS_CFG
`0x7c0000`, and enables caching. It reads PM1 control through a 16-bit MMIO
load at `0xfed80804`, obtaining the declared diagnostic cold-S0 value zero.
It executes the memory-source MOVSX sleep-type lookup and returns to the caller.
The original WRMSR `0xc00110e0` captures modeled CPU and memory-mapping state
with resume entry `0x020300ac`. The pinned `cpu/amd/msr.h` names this register
`S3_RESUME_EIP_MSR`.
[The board's common resume-entry code](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/cpu/noncar/write_resume_eip.c)
describes a write-once operation that triggers a microcode CPU-state save to the
CC6 save area, with state restoration and execution at that entry on resume.
The platform now implements a functional lifecycle for its represented state,
described below; this does not establish physical CC6 layout or fault delivery.
Execution continues into `enable_pci_mmconf`, writes `0xf8000019` to
`0xc0010058`, and returns. It reads P-state limit `0xc0010061` as zero and P0
definition `0xc0010064` as `0x8000000000000828`, calculates and stores 1000 MHz,
then reads APIC base `0x1b` as `0xfee00100` and tests its bootstrap-core bit.
It executes LFENCE/RDTSC and carry/borrow arithmetic, enables the LPC controller
through indexed PM register EC, and clears the LPC decode registers through
MMCONF. It sets SPI MMIO base FEC10000, enables chip select 0 and host/USB
prefetch, and programs the SPI mode/speed registers. It completes the indexed PM04 decode sequence, then configures SMBus and clears its status. It stops at
`0x020351e9`, bytes `c6 40 01`, writing unmodeled ASF offset01 at `0xfed80901`.
The pinned [PCI configuration setup](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/pci/amd_pci_mmconf.c)
writes `MMIO_CONF_BASE` to enable PCI configuration-space mapping.
The requested value selects base `0xf8000000`, bus-range encoding 6 (64 buses),
and enable=1. [AMD OSRR 56255, printed pages 27 and 129](https://www.amd.com/content/dam/amd/en/documents/processor-tech-docs/programmer-references/56255_OSRR.pdf)
defines those fields and requires UC configuration accesses. The model now
routes that window to PCI configuration callbacks as described below. The
original execution now accesses the represented LPC registers through that window.
The pinned [TSC frequency helper](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/cpu/tsc/tsc_freq.c)
selects a P-state using the low three limit bits, requires that state's enable
bit, and derives MHz from its frequency ID/divisor. Its original store at
`0x020344b4` writes `0x3e8` to `0x0203b50c`. The runner logs that actual successful
write without replacing or modifying it, and both cold/resume tests require it.
CPU/platform initialization and the next-stage transfer remain unfinished.

Each rejected instruction emits a `FIRMWARE_STATE` JSON record before the
diagnostic instruction-byte read. It records all currently represented CPU
registers, segment caches (ES, CS, SS, DS, FS, GS), descriptor tables, MMX/x87
state, MTRRs, TOP_MEM/TOM2, PM1 state, and valid/dirty cache-line counts.
Values representing registers are hexadecimal strings. Fixed MTRRs use the
model's bank order; variable entries correspond to MSRs `0x200` through `0x20f`.
The observer reads structures directly and does not invoke the guest memory bus.
The original-firmware regression saves the parsed record with the bootblock
SHA-256 to `logs/firmware-stop-state.json`.

This is inspection evidence, not a replayable snapshot or AMD CC6 save-area
format. RAM, cache-line contents, device internals, and unimplemented CPU state
are not serialized. Timestamp-derived MMX values can differ between runs.
The record makes the unmodeled read's ECX index and surrounding modeled state
inspectable, and includes MMIO configuration register readback.
Input errors and instruction-budget exhaustion do not emit this record.
The pinned board map places standard ACPI registers at offset `0x800`;
[the pinned AMD ACPI header](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/include/amdblocks/acpi.h)
defines PM1 control at offset `0x04`. The executed read therefore targets PM1
control. [The original ACPI source](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/acpi/acpi.c)
reads that register to determine sleep type. The partial device described below
handles this read; completing the firmware's PM1 operations is not yet proven.
Exit code 2 means a diagnostic CPU stop, not successful firmware boot.
A 100,000-step budget bounds the runner; the
regression suite also imposes a process timeout. The test pins the original
bootblock SHA-256 and checks its file bytes remain unchanged.

## Functional CPU S3 lifecycle

`firmware_resume.c` tests a write-once snapshot lifecycle for the state currently
represented in `x86_fw_cpu`, MTRRs, and TOP_MEM. Capture is limited to flat,
32-bit, ring-zero, non-paged execution with a readable DRAM entry. The platform
also saves and restores the MMIO configuration MSR with that capture. Quiescence
flushes and invalidates the functional cache; a failed flush leaves the snapshot
unchanged. Restore copies the saved CPU and mapping state, sets the captured
entry, and retains current RAM rather than rolling it back. A second capture
is rejected even after restore. Changed backing bindings and live cache lines
at restore reject instead of silently losing data. The caller must stop guest
execution; these APIs do not independently stop a CPU.

`firmware_platform.c` composes this snapshot with the CPU, memory, and PM1
models. The first supported S3-resume MSR write captures actual modeled state;
it does not merely store the entry address. Repeated writes stop without changing
CPU or captured state, including after wake. Read semantics have not been
established, so reads remain unsupported. No guest #GP is delivered yet.

A guest PM1 S3 request requires a captured state and successful cache flush.
The requesting instruction commits, then further CPU steps and bus operations
are blocked. An explicit platform wake restores saved CPU/mapping state,
retains RAM, leaves the capture latch set, sets PM1 WAK_STS, and resumes at the
captured entry. S1/S4/S5 requests reject. Failed capture, flush, or restore does
not report a completed transition. Native tests execute the WRMSR and PM1 store,
verify parking, deliberately lose CPU state, and verify restoration and RAM
retention. The snapshot unit tests additionally cover invalid bindings and live
cache lines at restore.

Save storage is internal to this emulator, not an implementation of AMD's
physical CC6 save-area layout. Unrepresented CPU state, physical save-area
visibility, reset retention, PSP coordination, other-device transitions, and
fault delivery still require evidence and implementation. This profile has only
CPU/memory/PM1 attached. Its constructor is not a warm-reset operation. These
limits prevent claiming stock-equivalent platform suspend/resume.

The pinned [resume-entry assembly](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/cpu/noncar/pre_c.S)
emits POST B0, refreshes its timestamp, clears BSS, and rebuilds the stack before
calling the bootblock C entry. The regression now executes these original bytes:

```powershell
build/firmware-cpu.exe images/gumboz-stock-bootblock.bin images/gumboz-stock-ap.bin --test-s3-wake
```

After the original capture write succeeds, this explicit test requests S3
through PM1 and delivers a host wake event. It does not patch instructions or
skip the capture. The original resume entry emits B0/A0/A2, reads PM1 S3,
skips the repeated capture, enables MMIO configuration, and reaches the same
indexed PM-read stop after 1,697 total steps (cold prefix plus resumed execution). The log is
`logs/firmware-s3-entry.log`. This host-triggered contract test is not a
ChromeOS-initiated suspend cycle, complete firmware resume, or OS return.

## PCI MMIO configuration decoder

`amd_mmconf.c` is independent of PCI device implementations. It models the
base, bus-count encoding, and enable fields of MSR `0xc0010058`, and translates
aligned 1/2/4-byte accesses into bus/device/function/register callbacks. All
nine documented bus-count encodings are supported. Diagnostic initialization
chooses zero for the unspecified base, with the mapping disabled. Reserved
fields/encodings and enabled windows not aligned to their size reject without
changing the register. Unaligned accesses and other widths are unsupported.
These conservative rejection rules are not a claim about silicon fault delivery.

The firmware platform routes decoded accesses through its existing UC-only
MMIO path. RAM aliases, enabled windows above 4 GiB, and overlap with the
implemented FCH/PM1 block reject atomically. Relocation and disable affect
subsequent accesses. The standalone decoder supports 48-bit base addresses,
but the current interpreter platform remains 32-bit. S3 capture/restore retains
the captured register value without replacing device callback bindings.

The original-firmware runner now attaches the partial LPC endpoint at 00:14.3;
unknown functions and registers stop. Unit tests also use
an explicit synthetic endpoint to verify BDF/offset/width translation, write
readback, rejected accesses, output preservation, UC enforcement, relocation,
collision rejection, and S3 restoration. The original bootblock test proves
that its MMCONF setup and LPC register accesses execute; PCI enumeration is not yet demonstrated.
The decoder is not yet attached to WHP's separate PCI configuration path.

## Fixed diagnostic timing profile

`amd_pstate.c` exposes only current-limit and P0-definition reads. The declared
profile allows P0 only; its enabled definition uses CpuFid=40 and CpuDfsId=8,
yielding 1000 MHz. Fields follow AMD OSRR 56255 revision 3.03 printed pages
129–131. This is a virtual timing profile, not a measured physical Gumboz SKU.
VID/current fields are diagnostic zeros with no voltage, power, or thermal
simulation. Other P-state registers, transitions, boosts, and all writes remain
unsupported. No unknown register returns a default success value.

The runner derives its virtual TSC rate from the same definition and scales
elapsed Windows QPC ticks accordingly. Integer conversion floors fractional
ticks, uses unsigned 64-bit TSC wrap, and rejects invalid counter rates before
changing output. The clock remains an elapsed-host-time diagnostic clock across
the host-triggered S3 test, not a reproduction of physical S3 clock behavior.
Unit tests compare the firmware's frequency formula with this clock rate and
check fractional conversion, monotonic scaling, wrap, and input rejection.

Original timing arithmetic now executes IMUL immediate forms `69`/`6b`, CWD/CDQ,
and DIV/IDIV `F6`/`F7` forms. IMUL supports word/dword destinations and sets
CF/OF for signed truncation, retaining undefined flags. Division supports byte,
word, and dword quotients/remainders with correct signed truncation for IDIV.
Zero divisors and quotient overflow stop atomically; guest #DE delivery is still
unimplemented. Other undefined arithmetic flags are retained. Memory sources
use the existing 32-bit address decoder; 16-bit memory addressing remains
unsupported. Tests compare 512 IMUL and 3,072 unsigned DIV cases against native
x86, plus signed division and CWD/CDQ cases, and verify divide-error/memory
failure preservation. This adds CPU semantics, not patches to guest arithmetic.

## Partial AMD PM1 device

`amd_pm.c` is independent of the software CPU and memory/cache model. The
runner attaches it through the platform MMIO bus; WHP does not yet attach it.
The pinned Picasso Kconfig selects `ACPI_AMD_HARDWARE_SLEEP_VALUES`, giving
S0=0, S1=1, S3=3, S4=4, S5=5. The explicit diagnostic entry initializes control
and status to zero. This is a cold-S0 input to this experiment, not a measured
silicon power-on state, executed PSP initialization, or a warm-reset model.

The partial model accepts 16-bit PM1 status accesses and 16/32-bit control
accesses. Control stores SLP_TYP and SCI_EN; SLP_EN reads zero. WAK_STS is
write-one-to-clear. These semantics follow the
[ACPI PM1 register specification](https://uefi.org/specs/ACPI/6.5/04_ACPI_Hardware_Specification.html).
Other register widths, addresses, control bits, and status sources reject
atomically. SCI_EN storage does not imply SCI delivery. Timer, event enables,
GPE, BM_RLD, GBL_RLS, SMI delivery, and I/O-port aliases remain unimplemented.

An SLP_EN write requires an accepting platform sleep handler. The runner's
handler supports the CPU S3 lifecycle described above. Acceptance records the
request and blocks further register writes;
the platform must stop guest execution and implement the transition. A separate
platform notification records S1/S3 wake and sets WAK_STS. S4/S5 cannot use that
resume operation. Their reboot/resume paths and warm-reset retention remain
unverified and unimplemented. Cold reset clears all state and handlers; it must
not be substituted for a warm reset or S4/S5 wake.

Tests cover handler acceptance/rejection, readback, wake status, W1C behavior,
invalid accesses, and preserved state after rejection. The original-firmware
tests verify its cold-S0 PM1 read and its resume-entry S3 read after the explicit
host-triggered transition, not a full firmware power-management sequence.

## Implementation boundary

`x86_firmware.c` keeps general registers, flags, CR0/CR3/CR4, segment hidden state,
GDTR, IDTR, and MMX/x87 aliased register state explicit. It implements the reset near jump, selected register
MOV/ALU/shift instructions, CLI/CLD, immediate byte OUT, 16-bit descriptor-table
memory operands, and ring-zero GDT code/data segment loads. Register forms of
immediate ADD/OR/AND/SUB/XOR/CMP support byte/word/doubleword widths and signed
imm8 extension; supported immediate and register-source ALU forms also accept
32-bit ModRM/SIB memory destinations. CMP remains read-only. PUSH/POP registers,
immediate PUSH, near CALL, and near RET use
SS's stack-address width independently of the operand width. CALL checks its
destination before writing a return address; failed stack callbacks leave CPU
state unchanged. MOV memory operands and LEA now support 32-bit ModRM/SIB
addressing, including default SS selection for ESP/EBP bases and segment overrides.
FF-group near indirect CALL/JMP and PUSH accept register or memory sources;
source addresses and values are obtained before SP changes. Indirect targets
are checked before pushing return addresses. INC/DEC register and memory forms
preserve CF. NEG supports byte/word/dword register or memory operands. BSF/BSR
support word/dword sources, set ZF for zero input, and preserve the undefined
destination in that case; other undefined flags are retained. Byte MOV and XOR
include the legacy high-byte registers. Tests cover memory update failure
atomicity, source/stack ordering, operand width, and bit-scan boundaries.
Absolute-address MOV forms A0–A3 honor independent address and operand widths,
segment bases/overrides, and partial-register preservation.
Protected code-segment writes and accesses beyond segment limits are rejected.
Only readable code descriptors are currently supported. Loading a supported
ring-zero GDT code/data descriptor sets its Accessed bit in guest memory when
that bit was clear. [Intel SDM Volume 3A, section 3.4.5](https://www.intel.com/content/dam/support/us/en/documents/processors/pentium4/sb/25366821.pdf#page=95)
specifies that loading a selector sets this descriptor bit when descriptor
memory supports writes. The update uses the guest-memory write callback and occurs only
after descriptor and far-jump target validation; a missing or failed callback
leaves CPU state uncommitted. Descriptors already marked accessed need no write
callback. Descriptor bases, limits, attributes, and far-jump targets come from
guest bytes. Unsupported
addressing forms or operations fail rather than being ignored. CPU state is
committed only after the instruction succeeds. REP STOS commits one element per
step: a failed element leaves CPU state unchanged, while earlier completed writes
remain visible. RF remains set through unfinished iterations and clears when the
instruction completes. Zero counts perform no memory access.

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
TSC writes, most CPUID leaves and MSRs, other memory and stack instructions,
paging, interrupts, guest exception delivery,
privilege transitions, and many other instructions remain to be implemented.
Reserved/unsupported control-register configurations stop execution. Logical
operations choose zero for architecturally undefined AF; multibit shifts retain
undefined OF. Tests cover partial-register preservation, arithmetic flags,
descriptor decoding, failed-transition atomicity, and fetch/unsupported failures.
For XOR, SUB, ADD, and CMP, 512 operand/width combinations compare results and defined
flags against actual host x86 instruction execution, including overflow boundaries.
Another 1,920 comparisons cover immediate arithmetic/logical operations and CMP,
including signed imm8, partial-register preservation, and byte/word/dword flags.
Accumulator immediate forms share the arithmetic implementation. MOVZX/MOVSX
handle byte (including AH through BH) and word register sources and 32-bit
ModRM/SIB memory sources. Destination widths are 16 or 32 bits; flags are
preserved and a 16-bit write preserves the upper register half. Tests compare
sign extension with native x86 instructions and cover segment overrides,
segment-limit failures, and failed bus reads without CPU-state changes.
16-bit memory addressing remains unsupported for these operations.
CL-counted SHL/SHR have
256 host comparisons covering masked counts, zero counts, and defined flags;
register DEC preserves CF.
MOV immediate-to-register/memory forms C6/C7 preserve flags, support 32-bit
ModRM/SIB addressing, and validate the complete destination before writing.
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
further original CPU initialization and a transfer to the next firmware stage.
Only actual execution beyond each checkpoint will establish further progress.

RDMSR/WRMSR use explicit backend callbacks, ECX as the full index, and EDX:EAX
as the 64-bit value even with 16-bit operand size. Missing/rejected callbacks
stop execution without changing CPU state. A rejected write must also leave
backend state unchanged. This is diagnostic failure handling, not delivered
guest #GP exceptions; exception delivery remains necessary work.

The AMD model now stores eight variable MTRR pairs and MTRRdefType, validates
48-bit base/mask fields, rejects reserved bits and memory types, and exposes
read-only MTRRcap. These follow OSRR 56255 printed pages 78, 80–81, and 119.
Unspecified reset contents are explicitly initialized to zero. Both callbacks
are connected through the firmware memory backend. Destination changes affect
subsequent accesses. Cache behavior currently covers UC/WB only; other memory
types, MMIO dispatch, and the complete cache hierarchy remain unfinished.

`amd_mtrr_type` now resolves the MTRR-selected memory type independently of
DRAM/MMIO routing. It applies the global enable gate, fixed-range precedence,
valid variable-range matches across the full 48-bit address, and default type.
Equal overlapping types retain their type, UC overrides all matches, and a
WT/WB overlap selects WT; other combinations return failure with the output
unchanged. All matches are collected before applying precedence. These rules
follow [AMD APM volume 2 revision 3.38, section 7.7.4, pages 217–218](https://www.scs.stanford.edu/~zyedidia/docs/x86/amd-manual.pdf).
Tests cover every fixed-range boundary, each variable pair, high-address
matching, disabled ranges, and all 125 ordered triples of supported types.
This resolver supplies the UC/WB cache backend when CR0.CD is clear. It does not
combine PAT or page attributes; paging remains unsupported.

## Functional cache state

The backend retains 64-byte lines in 64 sets with eight ways (32 KiB), using
deterministic round-robin replacement. Geometry follows the Family 17h L1 data
cache fields in OSRR 56255 pages 63–64. Instruction and data accesses share this
functional model; separate instruction caches, higher levels, physical replacement
policy, timing, probes, and multiprocessor coherence are not reproduced.

WB writes dirty cached lines; reads observe those writes before backing RAM does.
Eviction and WBINVD write dirty lines to RAM; WBINVD then invalidates all lines.
INVD discards lines without writeback. CR0.CD hits write back and invalidate before
accessing RAM, with no new allocation. These maintenance rules follow AMD APM
volume 2 section 7.6.2–3. UC accesses also bypass allocation. RAM accesses with
WC, WT, WP, undefined type overlaps, or paging stop explicitly instead of using
WB accidentally. The separate immutable ROM path supports UC/WP as described below.

All requested bytes, potential line fills, and dirty writeback destinations are
validated before an access changes cache or RAM state. A dirty line whose write
destination has become unavailable stops accesses and writeback conservatively;
this can block fetching guest INVD, although discard remains possible through
the backend API. Every WB access requires a readable full line, including writes
and cache hits. These restrictions are stricter than physical-cache behavior
and are explicit limits of this partial model.
Tests distinguish flush from discard, verify dirty eviction and CD behavior,
check failure atomicity, and execute WBINVD/INVD through the CPU decoder. The
original bootblock's first flushes operate on an initially empty cache; the dirty
cache effects are established by dedicated tests, not inferred from that boot.

## Runtime DRAM destination enforcement

`firmware_memory.c` owns the relationship between TOP_MEM, MTRR state, and a
512 MiB RAM backing allocation. Reads, writes, and instruction fetches use the
same AMD destination decoder. The full access is checked before copying, so an
access crossing from DRAM into MMIO cannot partially modify RAM or an output
buffer. Read-only and write-only fixed-range routing attributes are enforced
independently. An optional platform-bus callback receives only complete MMIO
transfers selected by the access direction. Mixed DRAM/MMIO transfers, address
wrap, non-UC device accesses, and cached DRAM aliases are rejected before device
dispatch. Device callbacks must reject atomically, preserving state and read
output. There is no RAM fallback after a device rejects a transfer. The current
runner attaches the separate partial AMD PM1 device.

The runner initializes TOP_MEM to the backing size and enables SYS_CFG's
variable DRAM routing bit. This is a declared post-DRAM diagnostic entry state,
not an execution of PSP initialization. TOP_MEM follows OSRR 56255 printed page
126's eight-MiB granularity. Changes above the allocation are unsupported by this
profile; misaligned values are rejected. IORRs remain unsupported.
The existing fixed-range decoder enforces the SYS_CFG and MTRRdefType gates.

The AMD model implements TOM2 (`0xc001001d`) with 48-bit addressing and eight-MiB
granularity. SYS_CFG bit 21 enables the exclusive upper DRAM window from 4 GiB
to TOM2. Bit 22 changes the default type there to WB when MTRRdefType.E is set;
explicit variable ranges still override it. The type-selection gate follows
OSRR 56255 page 123 and APM volume 2 page 62, independently of the bit-21 routing
gate. This is documentation-based validation, not physical hardware measurement.

The runner initializes unspecified TOM2 state to zero, representing no upper
DRAM. It permits enabled empty windows but rejects TOM2 above 4 GiB because it
has no upper-memory backing. Standalone tests cover nonempty windows, both
boundaries, enable gates, variable-type overrides, and rejected reserved bits.
Those tests do not establish runtime RAM access above 4 GiB; CPU addresses on
this execution path remain 32-bit.

Regression tests exercise changed boundaries, read/write direction, atomic
cross-boundary failures, rejected MSR state preservation, and a guest WRMSR
disabling DRAM followed by a failed instruction fetch. These establish runtime
destination enforcement, not full cache behavior or guest exception delivery.

## Partial CPU target profile

CPUID execution uses a callback separate from the instruction decoder. Rejected
queries leave CPU state unchanged. The diagnostic runner supplies these tuples
in EAX, EBX, ECX, EDX order, independent of the host CPU:

| Leaf | Tuple | Basis |
| --- | --- | --- |
| `80000000` | `8000001f 68747541 444d4163 69746e65` | Extended maximum and AuthenticAMD vendor |
| `80000008` | `00003030 00000000 00000000 00000000` | 48-bit physical/linear widths, no unimplemented extended-feature bits, one virtual thread |

The fixed fields follow AMD's [Family 17h Models 00h–2Fh OSRR 56255 rev 3.03](https://www.amd.com/content/dam/amd/en/documents/processor-tech-docs/programmer-references/56255_OSRR.pdf),
printed pages 57 and 68. ECX's topology fields are an explicit single-thread
diagnostic configuration, not a measured Gumboz CPU SKU. EDX is zero for this leaf.
Other leaves stop with their leaf/subleaf logged, even below the target's maximum;
there is no all-zero fallback for missing implementations.

This profile specifies hardware being modeled, not completed CPU capabilities.
In particular, 48-bit translation, the remaining extended leaves, CLZERO, IRPerf,
extended-state save/restore, and AP startup are not implemented. Their advertised
target values must not be treated as successful execution evidence. A complete
board profile must reconcile CPU identity and topology across CPUID, APIC, ACPI,
and firmware before this interpreter can replace the normal VM CPU path.

## Partial local APIC and load fencing

The independent `amd_lapic` model follows [AMD OSRR 56255 rev3.03](https://www.amd.com/content/dam/amd/en/documents/processor-tech-docs/programmer-references/56255_OSRR.pdf), pages 36–42 and 77: hardware-disabled reset at FEE00000, writable bootstrap-core bit 8, enable bit 11, and base bits 47:12. Bootstrap identity and ID zero are explicit single-CPU diagnostic inputs; this does not reproduce PSP initialization. Enabling the base register maps a UC-only 4 KiB window. Only read-only ID, TPR low eight bits, and software-disabled SVR vector storage are modeled. Reserved values, unsupported widths, version/LVT capability reads, software activation, and interrupt operations reject. No timer, IPI, interrupt delivery, INIT, SMI/NMI, or x2APIC support is claimed.

The platform rejects mappings overlapping RAM, FCH/PM1, or active PCI configuration space, and mappings above its 32-bit address space. Those are supported-profile restrictions, not silicon fault claims. S3 capture, sleep and wake require the APIC hardware disabled with initial TPR/SVR; only base/bootstrap MSR state is restored. Device suspend state remains unimplemented.

[AMD APM volume 3, publication 24594 rev3.14, page 148](https://www.phatcode.net/res/248/files/24594.pdf) defines LFENCE's load-ordering contract. LFENCE's `0f ae e8` encoding invokes an explicit load-ordering callback. All current platform loads complete synchronously; there is no speculative load queue or outstanding read transaction. This satisfies load ordering without flushing or discarding dirty cache lines. Missing/rejected callbacks stop execution without CPU-state commitment. Alternate LFENCE encodings remain unsupported. The test suite checks load/fence/RDTSC ordering, register/flag preservation, failure atomicity, and retained dirty WB data. This is not a model of speculative execution or its security properties.

[AMD APM volume 3, publication 24594 rev3.36, SFENCE instruction](https://www.amd.com/content/dam/amd/en/documents/processor-tech-docs/programmer-references/24594.pdf) defines SFENCE (`0f ae f8`) as ordering prior stores before subsequent stores, including draining store and write-combining buffers; it is weakly ordered with loads. The interpreter invokes a separate store-fence callback for this exact encoding. The platform implementation is valid only for its current single-CPU model: stores are synchronous, it has no store/WC queue, and its memory type path supports only UC and WB (not WC). Existing dirty WB lines are modeled coherent state and are not flushed or invalidated by SFENCE. Missing/rejected callbacks stop execution without CPU-state commitment; other encodings remain unsupported. Focused tests verify a pending-store backend is drained, callback rejection is state-atomic, reserved encodings reject, and no cache flush occurs. This does not model speculative execution or its security properties.

## Timer arithmetic and first indexed chipset access

ADC and SBB now support byte, word and dword register operands, accumulator and group immediates (including sign-extended imm8), and the interpreter's 32-bit memory addressing. SUB register,r/m forms are also supported. Native x86 comparisons cover 19,600 ADC/SBB cases and 1,176 SUB cases, all six defined arithmetic flags, incoming carry/borrow, upper-register preservation and high-byte destinations. Failed memory accesses preserve CPU state. LOCK, 16-bit memory effective addresses and architectural exception delivery remain unsupported.

OUT immediate-port and DX-port forms route byte, word and dword values to the bus, truncating the port to DX and the value to AL/AX/EAX as appropriate. Missing or rejecting backends stop without committing CPU state. The runner observes CPU POST output separately from delivery to a decoded LPC endpoint. Other port accesses use the platform interface; unknown ports reject.

The indexed PM sequence matches the pinned [Picasso early FCH initialization](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/picasso/early_fch.c), which calls `lpc_early_init` first. Its [LPC helper](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/lpc/lpc_util.c) reads `PM_LPC_GATING`, sets `PM_LPC_ENABLE`, and writes it back. The [board's southbridge header](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/picasso/include/soc/southbridge.h) assigns index EC, with enable bit 0, A20 bit 1 and AB-no-bypass bit 2. The [common ACPI-MMIO header](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/include/amdblocks/acpimmio.h) assigns index/data ports CD6/CD7 and explains their use before MMIO decode is enabled.

This identifies the hardware contract; it does not establish physical reset values. The supported LPC enable/decode/alias behavior is described below. A20 and other routing behavior remain unimplemented. Bootblock completion, firmware Verified Boot and kernel handoff remain unproven.

The existing WHP adapter in `windows.c` is not yet a reusable implementation of this contract: its PM index/data handling exposes the flash-probe value at index 8F and otherwise returns zero, while its SPI PCI base is fixed. The original-firmware path must not inherit that as a generic register model. A shared implementation needs indexed/MMIO aliases, supported register semantics and decode-controlled device routing, with the existing flash regressions retained during integration.

## Partial FCH/LPC platform model

`amd_fch_lpc` provides shared state for byte indexed PM I/O at CD6/CD7 and the EC MMIO alias at FED803EC. IN instructions route immediate/DX byte/word/dword requests to a backend and preserve unaffected accumulator bits; the PM device itself accepts only byte transfers. Unknown indices and unsupported register bits reject without state changes.

This diagnostic post-DRAM entry selects LPC disabled, represented decode/range registers zero, and the PM MMIO alias enabled. These values are not claimed as Picasso power-on reset or a reproduced PSP handoff. PMx04 decode programming remains unsupported; the model cannot yet change alias enablement. Older-family reset documentation is not treated as evidence for this board.

The MMCONF endpoint is PCI 00:14.3. Register 48 bit21 routes port80 only when PMxEC bit0 also enables the controller and an endpoint is attached. Both bits therefore affect actual transaction delivery. Registers 44, 4C, 60 and 90 represent disabled decodes/ranges and currently accept only zero; nonzero configuration, unsupported activation bits, unknown PCI registers and unsupported widths reject. Read/write subword lanes share the same decode word. There is no invented full PCI identity, generic zero-filled configuration space, LPC bus timing, DMA, A20 input or AB-bypass model.

The unmodified firmware enables LPC, then clears offsets 44, 48, 4C, 60 and 90 as observed in both cold and host-triggered resume traces. It next programs SPI base A0 and enables chip select 0; it then completes PM04 and reaches SMBus initialization and an unsupported ASF01 write. The original firmware has not yet enabled port80 decode; delivery gating is covered by device tests, not claimed from this firmware trace.

The existing S3 test remains an early CPU snapshot contract: capture/sleep/wake reject while controller or decode state is active. The PM index latch is captured and restored. Full chipset suspend/retention is not implemented. The WHP adapter has not yet been migrated to this module; its narrower flash-probe behavior remains separate and is still regression-tested.

## SPI mapping and immutable ROM

The diagnostic runner now requires explicit bootblock and AP-flash paths. Both original artifact hashes are checked before cold/resume tests and their bytes remain unchanged afterward. Flash must be exactly 16 MiB; missing/invalid input is an error. Attachment supplies the same `amd_spi` and `spi_nor` modules used by the Windows backend, with no persistence callback, asserted write protection and status1=9C. This is a declared read-only virtual flash profile, not captured physical flash status.

D14F3xA0 base bits31:6 relocate the 256-byte SPI MMIO window; base zero leaves it unmapped. Every accepted base change affects real routing. Mapping collisions with RAM, FCH, APIC, ECAM or the 4 GiB boundary reject atomically, including attempts to move other devices over SPI. Bit1 represents chip select 0 ROM enable. Alternate chip select, abort and TPM routing controls remain unsupported. With CS0 enabled, this profile reserves the entire top 16 MiB against other device windows, even while range2 decode is disabled; this is a conservative supported-profile restriction.

ROM access additionally requires D14F3x48 bit4 and range2 at x6C/x6E, matching the pinned `lpc_enable_rom` implementation. The explicit diagnostic range starts FF00 and ends FFFF in 64 KiB units, with decode initially off; it is not a silicon reset claim. The supported range stays within FF000000..FFFFFFFF and indexes the original AP bytes at their physical offset. Partial range writes change accessibility; invalid or unsupported ranges reject. Low legacy-ROM mirroring remains absent.

The immutable ROM read path accepts UC or WP memory types, honors decode/range bounds and rejects paging, DRAM routing, cached aliases and writes. WP reads do not allocate modeled cache lines: with immutable backing they return identical data, but CPU cache occupancy and physical timing are not reproduced. Functional controller read-ahead is described below. Mutable flash would require a separate cache-coherence design before being enabled here. SPI command reads return actual backing bytes; attempted program/erase operations report controller errors and cannot modify the original image.

Tests verify real SPI transactions across relocation, readonly erase failure, ROM range gates, UC/WP reads and instruction fetch, and collision checks. The original bootblock has only configured SPI so far: its stop state records zero SPI commands and no guest ROM fetch is claimed. It now executes the prefetch setup and SPI mode register writes, completes PM04, then enters SMBus initialization (details below). S3 capture/sleep/wake reject changed SPI state and noninitial ROM configuration; no full device suspend support is claimed.

## Host/USB prefetch controls and subsequent SPI setup

D14F3xB8 bits24 and23 now configure independent host and USB read-ahead policies through the shared immutable-ROM model. The pinned `lpc_enable_spi_prefetch` sets both. The [AMD Family15h BKDG 55072](https://www.amd.com/content/dam/amd/en/documents/archived-tech-docs/programmer-references/55072_AMD_Family_15h_Models_70h-7Fh_BKDG.pdf), pages 886 and 890–891, corroborates the shared LPC/SPI range gates and prefetch controls; it is not used as proof of Picasso reset values or buffer geometry.

When enabled, a requester fills an internal 64-byte software buffer and subsequent reads in it use the buffered bytes. When disabled, reads bypass it. Changing configuration invalidates buffers. Host and USB state are independent; complete bounds validation precedes output/counter changes. This models functional read-ahead over immutable data, not measured hardware buffering, arbitration or timing. No USB controller is present, so USB-requester behavior is covered by unit tests only. Invalid control bits reject; reads and subword writes expose the same B8 state. Noninitial prefetch state blocks the limited S3 contract.

The original firmware now writes B8=01800000, SPI_CNTRL0=40C00000, SPI speed configuration=1000 and SPI100 enable=1. Its next read is CD7 after selecting PM index07, the high byte of PM04 in this build's byte-at-a-time read. The pinned [PM helper](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/acpimmio/mmio_util.c) reads the full PM04 word, sets ACPI-MMIO decode bit1, then writes it back. That register contract is now implemented below. Zero SPI commands and zero ROM backing reads are recorded at the stop; register setup alone is not a ROM/CBFS load or bootblock completion.

This path also exposed missing CMP register,r/m, SETcc and byte INC/DEC forms. They now execute with native-x86 comparisons covering all SETcc conditions, register/high-byte/memory destinations, prefix handling, CMP destination preservation and INC/DEC carry preservation. Fault delivery and unsupported addressing restrictions remain unchanged.


## PM04 ACPI-MMIO decode control

PM04 bit1 now gates every represented FCH ACPI-MMIO endpoint, including PM1.
CD6/CD7 byte access to indices04..07 and aligned MMIO byte/word/dword access
at FED80304 share one little-endian register. Disabling via either interface
hides the MMIO aliases; indexed I/O remains available to re-enable them.
PCI configuration, APIC and SPI MMIO remain independently decoded.
Unimplemented controls, including BIOSRAM bit0, reject without state changes.

The initial value2 preserves the declared post-DRAM diagnostic entry with MMIO
already accessible. It is not evidence of physical reset or PSP initialization.
The limited S3 contract requires this initial decode state; tests reject capture
with decoding disabled and retain the existing early capture/wake coverage.

At the earlier PM04 checkpoint, the unmodified bootblock completed its full
PM04 read/modify/write and reached PM00 at FED80300 after 1316 cold steps or
1822 host-triggered S3 steps, stopping at IP020351C6 with result2. The pinned
[SMBus initializer](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/soc/amd/common/block/smbus/smbus_early_fch.c)
first reads PM00 to configure SMBus/ASF I/O decode, then programs timing and
clears host/slave status. The implemented subset and current stop are described below.
The JSON evidence records acpi_mmio_decode=00000002. The bootblock has not
completed, and there is still no original firmware-to-kernel handoff.


## PM00 and SMBus/ASF initialization

PM00 bits15:8 and bit4 now map the SMBus and ASF I/O windows (base and
base+20h). Indexed and MMIO PM00 accesses share state; unsupported PM00
controls reject atomically. CF9 reset and legacy I/O enable remain unsupported.
The fixed MMIO banks at FED80A00 (SMBus) and FED80900 (ASF) use PM04 gating
independently of I/O decode. Changing the I/O base immediately removes its old
alias. The controller model is separate from the LPC/PM decode model.

The partial amd_smbus model implements byte status reads, host W1C flags with
busy preserved, SMBus slave W1C flags, SlaveInit returning its represented
receive state to idle, and a nonzero timing divisor. ASF host status has a
separate mask including LastByte; ASF01 is deliberately unsupported. Reserved
status bits ignore writes; unimplemented registers and transfer commands reject.
No transactions, slave devices, interrupts or physical timing are claimed.
Idle status, PM00=0 and timing=B0 are declared diagnostic entry values, not
captured Picasso reset state. Any controller write blocks the limited S3 path.

The pinned initializer and header establish the accessed offsets. Common FCH
semantics are corroborated by [AMD55072](https://www.amd.com/content/dam/amd/en/documents/archived-tech-docs/programmer-references/55072_AMD_Family_15h_Models_70h-7Fh_BKDG.pdf),
sections 3.26.6.2/3.26.6.3 and PMx00: independent address decoding, W1C status,
and the 66MHz/(4*divisor) timing relationship. This older-family document does
not prove every Picasso field. In particular its ASF register list has no
ASF01 definition, despite the pinned initializer writing it; that discrepancy
must be resolved before accepting the access.

Original cold/resume execution now stops at IP020351E9 after 1326/1832 steps,
result2, on that ASF01 byte write. Accepted writes recorded in both tests are
PM00=B10, timing=29h, SMBus host status=FF, slave status=1F, ASF host status=FF.
The firmware and AP hashes remain unchanged. Completing these initialization
writes is not a completed SMBus controller, bootblock or firmware handoff.

The follow-up [ASF01 investigation](firmware-asf01-investigation.md) records
the exact original instruction, upstream source ancestry, and the newly acquired
AMD55570-B1 public reference. That reference does not resolve ASF01 semantics.


## Stock next-stage inventory

`python tools/inventory_firmware_stages.py` produces
`logs/firmware-stage-inventory.json` from the pinned AP image without modifying
or executing it. It validates a unique structural FMAP, walks aligned CBFS file
records within COREBOOT/FW_MAIN_A/FW_MAIN_B, bounds-checks metadata and stage
lengths, and hashes the stored stage bodies. Literal FMAP strings inside firmware
code are not accepted as valid maps. This is a pinned-layout inventory, not a
complete generic CBFS validator or a firmware authenticity verifier.

All three regions contain the same romstage body: 51848 stored bytes, no
compression, load/entry 02040000, memory extent 330416 bytes. Its SHA-256 is
`e32e8ba855a0aa6d4c71a1ce5d251833d4271cf4b67593912d01b3d6fe636bc1`.
Ramstage's stored bodies also match: 115237 bytes, compression 1, load field 0,
entry field 10000000 and memory extent 1107248. The inventory does not interpret
these ramstage fields as permission to jump directly to an address; decompression
and relocation/loading semantics still belong to the original firmware path.

The pinned [run_romstage implementation](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/lib/prog_loaders.c)
runs vboot logic, locates the stage, loads it, then transfers control. Therefore
finding matching bytes does not prove selection, verification or handoff.
[The serialized definitions](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/e6103af7ae/src/commonlib/bsd/include/commonlib/bsd/cbfs_serialized.h)
provide the stage and file layouts used by this inventory. The original
bootblock remains stopped at ASF01; no stage execution milestone changed.


## CPUID capability correction

The firmware platform bus now owns the two represented extended CPUID leaves;
the diagnostic runner delegates and logs rather than maintaining separate values.
Fn80000008 EBX is zero in this partial model. Previously it copied the physical
value 7, incorrectly advertising CLZERO, IRPerfCount and FP error-pointer
save/restore operations that are not implemented. AMD55570-B1 page 81 defines
these capability bits. They must only be restored after the corresponding
instruction, MSR lifecycle and save/restore contracts exist.

This deliberately exposes a partial virtual CPU capability set and does not
claim exact physical-SKU equivalence. The extended maximum leaf remains the
selected target's 8000001F; unimplemented queries inside that range still stop,
so the CPUID interface itself is incomplete. Unknown leaves preserve output,
and paused/null-output accesses reject. Both original cold/resume regressions
require the corrected mask and still reach the same ASF01 stop. The WHP CPU
backend is separate and was not changed.
