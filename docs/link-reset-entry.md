# Original Link reset-entry checkpoint

The standalone `vmm/tools/whp_link_reset_probe.c` starts the original 8 MiB AP
image at CS=f000, hidden CS base=ffff0000, IP=fff0. It maps only the top 8 MiB
as read/execute ROM, uses the native WHP CPU, captures byte POST writes, and models the two documented timestamp scratchpads.
Other hardware accesses stop without supplying responses or advancing RIP.
This is a diagnostic mapping/register fixture, not a complete Intel reset-state
model. It supplies neither DRAM nor a low ROM alias. CPUID and supported MSR
behavior remain the backend's, not an emulated Ivy Bridge profile.

## Initial checkpoint before scratchpad implementation

The hash-checked original image reached POST 01, loaded protected-mode CS=0008
with base zero, then reached POST 10. It stopped at RIP fffffa6e on OUT DWORD
CF8=800000dc, before servicing that instruction. Exit code 3 deliberately means
unsupported access, not successful firmware boot. Source, executable, image
and output hashes and the ten-second external timeout are recorded in
`logs/whp-link-reset-probe.json`; raw output is in the adjacent `.log`.

Original instructions show the following CFC write would use the low TSC value
saved in XMM2, followed by CF8=8000fad0 and a CFC write of the high value from
XMM1. The pinned published `store_initial_timestamp` source names these
host-bridge SKPAD and SATA SP. Intel 326776-003 section 14.1.45 independently
defines SATA D0h as a 32-bit software scratch register. The published source
and limits are pinned in `link-reset-entry-inventory.json`. No register model
was inferred from an arbitrary nearby definition or added to bypass this stop.

Build with:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror vmm/tools/whp_link_reset_probe.c -lwinhvplatform -o vmm/build/whp-link-reset-probe.exe
```

Before running, require AP SHA-256
`3867f2efe74abf5b252885955cc8f62e877085bc07d65f7545e4872cf3c05c90`.
Run `vmm/build/whp-link-reset-probe.exe images/link-stock-ap.bin` with an external
ten-second subprocess timeout; WHP execution can otherwise retain control.
The focused build succeeded and the probe returned the expected explicit stop.
No production device code changed, and no full suite was rerun for this probe.

At that checkpoint, the next required model was PCI configuration routing and
the scratchpad registers, followed by the bootblock's chipset configuration.
This checkpoint does not establish original firmware stage transition,
Verified Boot, kernel selection, or original Link storage discovery.

## Published host-bridge scratchpad contract

Intel [326769-004, section 2.5.37, printed page 79](https://www.intel.com.tw/content/dam/www/public/us/en/documents/datasheets/3rd-gen-core-family-mobile-vol-2-datasheet.pdf)
identifies PCI 00:00.0 DC-DFh as SKPD: all 32 bits are read/write software
storage, reset to zero, with no hardware functionality. The table labels its
reset/power domain Uncore. The configuration summary on page 45 independently
lists the same address, reset value and access type. The PDF hash and exact
source location are now pinned in `link-reset-entry-inventory.json`.

This resolves the earlier missing host-bridge definition. The published
bootblock calls it SKPAD; the datasheet calls it SKPD. Both identify D0:F0 DC.
The previous SATA SP source independently covers D31:F2 D0. These are distinct
registers with distinct owners; neither is LPC BIOS_CNTL at D31:F0 DC, nor the
MCHBAR sticky scratchpad.

The scratchpad implementation must retain arbitrary firmware-written timestamp data
in these documented storage registers instead of accepting and discarding
writes. Initialize host-bridge SKPD to its documented reset value when creating
the reset fixture. Do not infer warm-reset or AHCI-reset behavior from that
initial value: the applicable reset domains must be modeled separately. PCI
configuration routing and unsupported-access stops must remain explicit.

The source-only update at d17af60 did not advance firmware execution. The
following implementation builds on those pinned definitions.

## Timestamp scratchpad execution

`link_boot_scratch.h` provides a deliberately partial reset-fixture model. It
accepts DWORD address selections 800000dc and 8000fad0 and DWORD data accesses
at CFC, retaining each scratchpad independently. Other selections, ports and
widths fail without mutation. This is not a complete PCI configuration bus;
byte/word data accesses remain explicitly unsupported. Construction starts
both scratchpads at zero; no warm-reset or AHCI-reset operation is inferred.

The unmodified original AP image now executes both timestamp writes. The
probe records their actual values (not fixed expected timestamps), then stops
before OUT CF8=8000f8dc at RIP fffffa94. That selection targets LPC BIOS_CNTL,
not host-bridge SKPD. No response for it is supplied. Native CPU behavior and
the top-ROM-only mapping remain unchanged. This is progress through original
bootblock instructions, not a stage transition or an authentic boot chain.

`vmm/tests/test_link_boot_scratch.c` checks initial values, independent retained
data, readback, and rejection without mutation. The bounded original-image
test `vmm/tests/test_link_reset_scratch.py` checks the exact transaction sequence,
retained values and next stop. It pins the AP hash before and after the run and
records source/executable/log hashes in `logs/whp-link-reset-scratch.json`.
Failure replaces any prior passing report. Both tests are registered in the
full native Windows suite.

The next register is documented in Intel 326776-003 section 13.1.33, page 489:
LPC BIOS_CNTL is an 8-bit register with default 20h in the Core power well.
It combines SPI read policy, BIOS write controls, lock/SMI behavior and a
read-only Top Swap status. Its source and extraction hashes are pinned in the
inventory. It must not be implemented as another plain scratchpad.

Validation: the full `vmm/test-windows.ps1` run finished with exit 0 and the
final all-regressions-passed marker. Evidence is in
`logs/native-suite-link-reset-scratch.log` and its `.exit` file. The run includes
both new tests and the existing original-kernel, installed-system and device
regressions. Passing it does not establish Link storage discovery, desktop
operation or firmware Verified Boot. Review found no implementation correctness
issues; the stop test observes the pre-handler RIP and transaction sequence,
not a separate final VP-register readback.

## LPC and SPI data needed after the current stop

Static decoding of the pinned original AP bytes at fffffa8b-fffffab9 shows
a byte read of BIOS_CNTL at fffffa99, followed by `(old & 0xf3) | 0x08` and a
byte write at fffffab9. With the documented initial 20h, this produces 28h.
It changes only the SPI read configuration field; it does not request a BIOS
write-enable or lock transition. This is static evidence, not an executed
transaction. Following instructions program RCBA to fed1c001 and access GCS
at fed1f410 before selecting component descriptor DWORD zero through FDOC.

The original AP contains descriptor signature 0ff0a55a at file offset 10h.
The pinned Link-era ifdtool layout decodes FLMAP0=02040003, component base 30h,
and FLCOMP=49300024. Its write/erase selector is 1 (33 MHz). Independently
running that published ifdtool with `-d` agrees with the read-only Python
decoder. These are properties of the preserved firmware image, not physical
frequency measurements. Intel 326776-003 sections 22.1.23-24, pages 886-887,
define FDOC selection and FDOD data: selecting 1000h requests component DWORD
zero. Returning this data requires a descriptor-mode controller initialized
from the same image. A hardcoded success response is not a controller model.

Run `python vmm/tools/inspect_link_spi_descriptor.py` to reproduce the pinned
image decode. Empty, truncated and modified-image inputs were verified to
fail. `docs/link-spi-descriptor-inventory.json` records source revisions,
hashes, original instruction interval, the independent tool run and limits.
The published ifdtool C/header files were compiled unchanged with a separate
Windows constructor calling `_set_fmode(_O_BINARY)`; without it, Windows text
mode causes a short read. The adapter changes host file handling only.

The existing immutable-ROM read-ahead model is not yet wired into this WHP
probe. Its host/USB enable bits also do not directly represent Intel's three
valid cache/prefetch modes. Before accepting BIOS_CNTL writes, provide the
corresponding ROM access behavior and preserve the security-control state;
unsupported security transitions must remain explicit. The runtime stop is
still fffffa94. No device code changed in this follow-up source audit, and
the full-suite result remains the preceding scratchpad run.

## WHP ROM-access observation boundary

A focused synthetic probe, `vmm/tools/whp_rom_access_probe.c`, tests the
primitive needed to intercept ROM data reads while leaving instruction fetch
native. It starts with read/execute permissions, attempts execute-only,
restores read/execute, then unmaps the page. Each case exercises a byte load,
byte store and instruction fetch in the same partition. The external runner
limits execution to ten seconds.

On this host, execute-only mapping returns E_INVALIDARG. The probe explicitly
unmaps afterward rather than assuming what a failed map call did. That
unmapped fallback traps all three access types. Read/execute mappings let
loads and instruction fetches reach the POST I/O marker and trap stores.
Restoring the mapping restores those results. Therefore execute-only page
permissions are not a usable way to isolate data-read callbacks here. The
`permissions=4` lines describe requested permissions; after rejection, their
effective mapping is unmapped, not a successful execute-only mapping.

Microsoft's [WHvMapGpaRange documentation](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvmapgparange)
provides access flags and replacement semantics but does not promise every
flag combination on every host. The [instruction emulator API](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-instruction-emulator/funcs/whvemulatortryemulation)
requires inspecting EmulationSuccessful in addition to HRESULT. Its presence
is not evidence that arbitrary instructions at an unmapped ROM fetch can be
executed. That alternative has not been tested by this probe.

Reproduce with:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror vmm/tools/whp_rom_access_probe.c -lwinhvplatform -o vmm/build/whp-rom-access-probe.exe
python -c "import subprocess; subprocess.run(['vmm/build/whp-rom-access-probe.exe'],check=True,timeout=10)"
```

The observed output and hashes are in `logs/whp-rom-access-probe.log` and
`.json`. This is a synthetic host capability diagnostic, not an original
firmware test. No production mappings or chipset register handlers changed.
It rules out one callback-routing approach on this configuration; it does not
prove that ROM policy emulation is impossible or that every WHP host behaves
the same way. Full Windows regressions were not rerun for this standalone
diagnostic. Original Link firmware remains at the LPC selection stop.

## Unmapped-ROM instruction emulation experiment

`whp_rom_emulation_probe.c` tests the alternative to execute-only mappings.
The mapped-code MMIO-load control succeeds. With code unmapped, the native
exit contains zero instruction bytes. WHP's emulator can fetch those bytes
through the supplied read callback and execute the tested memory load.
Supplying the exact fixture bytes also succeeds for a load, immediate move,
NOP and short jump. Each successful case checks the resulting RIP and register
values, and rejects writes to the immutable fixture. This is a small tested
instruction set, not evidence for arbitrary x86 execution.

A separate MOV CR3,EAX case supplies aligned value 2000h with paging disabled.
It returns HRESULT S_OK but emulator status 2 (InternalEmulationFailure),
EmulationSuccessful=0, no register-set callback, unchanged RIP and CR3=0.
Thus HRESULT alone would produce a false success claim.

`whp_link_unmapped_rom_probe.c` then starts the hash-checked original AP image
with no GPA ROM mapping. Read callbacks serve bounded, unchanged image bytes;
POST and the existing scratchpad subset are the only accepted I/O. The original
reset jump, CLI and ordinary instructions execute, and POST 01 is observed.
Execution stops at CS=f000, hidden base ffff0000, RIP=f9ab: original bytes
`0f22d8` (MOV CR3,EAX). Emulator status is again 2. An independent final VP
readback reports RIP=f9ab and CR3=0; no retry or skip occurs. The physical
address reported by WHP for these fetch exits is page-aligned fffff000, so it
must not be substituted for the instruction address.

This experiment establishes ROM-callback instruction fetch for the exercised
instructions, but rules out treating WHP's instruction helper as a complete
firmware CPU in this configuration. Supporting privileged instructions needs
an explicit architectural implementation and tests; returning success or
merely advancing RIP is not an acceptable fallback. The native-mapped probe
remains independently working through the timestamp writes to fffffa94.

Build the synthetic probe with `-lwinhvplatform -lwinhvemulation`. Build the
original-image diagnostic with those libraries and `-Ivmm/include`; both use
C17 and `-Wall -Wextra -Werror`. Run each with an external ten-second timeout.
The original-image command takes `images/link-stock-ap.bin` as its sole
argument and requires the AP hash above before execution; exit 3 means an
explicit unsupported stop. Source, executable and output hashes are recorded
in `logs/whp-rom-emulation-probe.json` and
`logs/whp-link-unmapped-rom-probe.json`. The original AP hash was unchanged
after execution. No production backend or virtual-device implementation
changed, and no full-suite rerun or further firmware stage progress is claimed.

## Separate software-CPU Link reset fixture

`vmm/tools/link_firmware_cpu.c` runs the original AP using the existing
`x86_fw_step` interpreter with bounded read-only top-ROM access and the shared
timestamp scratchpad subset. It neither invokes WHP nor adds an instruction
fallback to it. The runner has a 256-step bound; the recorded invocation also
has a ten-second process timeout.

The existing interpreter executes the original MOV CR3,EAX, LIDT, LGDT and
protected-mode transition. POST 01 and POST 10 occur, with CS=0008/base=0 after
the far jump. The next explicit stop is fffffa40, bytes 660f6ec0, MOVD XMM0,EAX.
At that checkpoint the interpreter accepted only the non-66 MMX form of this transfer
and rejects the SSE2 form. The runner verifies the failed step leaves the
entire CPU structure unchanged. This result identifies a concrete instruction
gap rather than a missing ROM-callback primitive. It does not establish a
firmware stage handoff or exceed the native-mapped backend's checkpoint.

The CPU initialization is still a fixture: it uses `x86_fw_reset` defaults,
including zero GPRs rather than a board-specific reset signature in EDX. No
CPUID, MSR, clock, guest exception-delivery or paging backend is supplied.
These limitations must be resolved independently; do not combine this fixture
with the AMD platform devices and call it an Intel board. The existing CPU
model explicitly stops for unsupported execution modes.

Build and run:

```powershell
clang -std=c17 -O2 -Wall -Wextra -Werror -Ivmm/include vmm/tools/link_firmware_cpu.c vmm/src/x86_firmware.c -o vmm/build/link-firmware-cpu.exe
```

Require the pinned AP hash above, then run `vmm/build/link-firmware-cpu.exe
images/link-stock-ap.bin` with an external ten-second timeout. Exit 3 denotes
an unsupported stop, not boot success. `logs/link-firmware-cpu.json` records
the invocation, input/source/executable/log hashes, observed POST values and
fixture limitations. The image hash was unchanged after execution.

The existing CPU reset/register/flags/I/O/failure tests were freshly rebuilt
and passed. No CPU or device implementation changed for this diagnostic, so
the full Windows suite was not rerun. Implementing SSE2 MOVD will require
separate XMM state, appropriate enable/fault handling, and regression coverage;
reusing the MMX/x87 register storage would not reproduce its semantics.

## SSE2 MOVD implementation

The software CPU now implements the register forms of legacy SSE2 MOVD
(66 0F 6E/7E). XMM0-XMM7 have independent 128-bit storage. Transfers into
XMM copy 32 bits and clear the upper 96; transfers out copy the low 32 bits
without changing the source. x87/MMX state and arithmetic flags are preserved.
The semantics follow Intel SDM 253667-060US, MOVD/MOVQ pages 4-55 through
4-58, and the Type 5 exception table in 253666-060US page 2-30. Source and
extract hashes are pinned in `link-sse-movd-inventory.json`.

CR0.EM, CR0.TS or missing CR4.OSFXSR cause an atomic INVALID stop; this does
not deliver #UD/#NM to a guest. Unsupported memory forms remain explicit.
The existing interpreter still excludes paging and unsupported privilege modes.
No general SSE implementation or complete Intel CPUID profile is implied.
The generic reset fixture zeroes XMM storage; this is not a hardware reset
observation. XMM state is included in the existing firmware diagnostic JSON.

A new permanent regression compares 1,280 register transfers with native MOVD
results: both code-size modes, both directions, all XMM/GPR indices and five
bit patterns. Full CPU-state comparison also checks unrelated registers, flags
and x87/MMX preservation with a pending x87 exception. Eight rejection cases
check missing OSFXSR, EM, TS and unsupported memory forms without mutation.
The missing implementation failed the new test before the instruction change.

The unchanged original Link AP now passes fffffa40 and stops at fffffa49,
RDMSR with ECX=1b (IA32_APIC_BASE), because this separate runner supplies no
MSR backend. `logs/link-firmware-sse-movd.json` records exact hashes and the
bounded invocation. The original image hash remained unchanged. The shared
software CPU and native-mapped WHP path remain separate; this is not a
firmware stage transition.

The full native Windows suite completed with exit 0 and its final pass marker
after this change (`logs/native-suite-firmware-sse-movd.log` and `.exit`).
Independent review found no actionable correctness issues. This validation
covers the added instruction subset and preserved regressions, not complete
SSE2 support, firmware handoff, or a Link desktop.

## Intel APIC reset-state subset

The Link software fixture now has its own `intel_apic_reset.h` initial state.
Intel SDM 253668-060US sections 10.4.4, 10.4.7.1 and 10.12.5.1 document the
reset base FEE00000h, BSP selection, hardware-enabled xAPIC mode, zero TPR
and SVR=FFh. Hardware enable and SVR software enable are separate: the latter
is clear at reset. The existing AMD initializer starts hardware-disabled and
uses a fixed 48-bit address mask, so it is not reused as an Intel reset profile.
Sources and extraction hashes are in `link-apic-reset-inventory.json`.

The new subset accepts only MSR 1Bh reads and aligned DWORD reads of APIC
ID, TPR and SVR at their reset addresses. It exposes initial state, not a fully
functional interrupt controller. Every write and all other register accesses
remain unsupported. There is no fabricated version value, EOI completion,
mode transition, timer, interrupt, INIT or SIPI success. ID and BSP role are
explicit topology inputs; the running fixture chooses BSP ID0 and does not
claim to reproduce the physical machine's full topology.

The original image now reads IA32_APIC_BASE=FEE00900h and takes its BSP branch.
The next stop is fffffa58, bytes 0faef0 (MFENCE), still unsupported by the
software interpreter. The failed step leaves CPU state unchanged. The exact
command, source/executable/image/log hashes and timeout are recorded in
`logs/link-firmware-apic-reset.json`. The image hash was unchanged afterward.
This advances the separate software path; the native-mapped WHP path is
unchanged and neither demonstrates a firmware stage handoff.

The permanent reset-state tests cover BSP/AP identity, hardware/software
enable distinction, initial register values, rejected widths and addresses,
unknown MSRs, and preservation of outputs/state on rejection. Review found
no actionable correctness issues.

The full `vmm/test-windows.ps1` run completed with exit 0 and the final
all-regressions-passed marker (`logs/native-suite-intel-apic-reset.log` and
`.exit`). This includes the new Intel reset-state tests and preserves the
existing AMD/device/guest regressions. It does not certify interrupt delivery,
Link storage discovery, a firmware stage transition or Verified Boot.

## MFENCE backend contract

The interpreter now recognizes MFENCE encodings 0F AE F0 through F7 and
requires a separate `memory_fence` callback. A missing or rejecting callback
stops without committing CPU state. The callback must make prior loads/stores
globally visible within the modeled system before later memory accesses.
It must not mutate state on rejection. This is distinct from the existing
load-only fence and from cache writeback/invalidation. Intel253667-060US
page 4-22 is pinned in `link-mfence-inventory.json`.

The Link reset fixture binds this callback because all its accepted ROM/APIC
reads and PIO operations complete synchronously in one thread. It has no RAM
write callback, posted memory stores, DMA, speculative accesses or deferred
transactions. Under those constraints there is no pending memory work for
the fence to complete. Adding mutable memory or asynchronous devices requires
revisiting this proof; a constant-success callback must not be copied into
a backend with pending transactions. The AMD platform has not been bound
to this callback. No instruction-stream serialization or physical cache
flushing is claimed.

The permanent test uses a backend with an actual queued store: a subsequent
data read cannot succeed until the fence makes that store visible. It covers
all eight encodings, missing/refusing callbacks with unchanged CPU/backend
state, preserved registers/flags, and absence of cache-flush callbacks. It
failed before implementation and passed afterward; existing LFENCE tests
also passed.

Original Link firmware now passes MFENCE and stops at fffffa5b (RDTSC), with
CPU state unchanged on that unsupported step. The runner still supplies no
clock backend. `logs/link-firmware-mfence.json` records the exact invocation
and hashes; the original AP hash remained unchanged. This is not a stage
transition or a complete Intel CPU/platform profile.

The full native Windows suite completed with exit 0 and its final pass marker
(`logs/native-suite-firmware-mfence.log` and `.exit`). Independent review
found no actionable issues. The passing suite validates this instruction/backend
contract and existing regressions; it does not establish a clock model, complete
firmware execution or a graphical desktop.

### Clock-source and stage-linkage audit

The public coreboot snapshot `4bef46f6aa2be4e5ede97541673685ff6e1c3795`
explicitly identifies internal revision
`277622db171f0cec82dc7beec437111896730d41`, matching the revision previously
extracted from the original AP image. The publication message says third-party
files were stripped and reports a disassembly comparison. This strengthens
source provenance; it is not an independent reproduction of the full image.
URLs and source hashes are in `link-clock-source-inventory.json`.

Timing must be separated by firmware stage:

- Bootblock stores a raw RDTSC result in the host and SATA scratchpads.
- The northbridge Makefile links its own `udelay.c` into romstage and SMM.
  It reads MSR `0xce`, extracts bits 15:8, and multiplies that ratio by 100
  to obtain TSC ticks per microsecond. The source comment mentioning 100 MHz
  must not be mistaken for the complete TSC rate: the executable expression
  includes the ratio.
- The original config selects `CONFIG_UDELAY_LAPIC=y`. The LAPIC Makefile
  applies this to ramstage, where family 6/model 3a uses a 100 MHz timer,
  divider 1, periodic mode, and a masked interrupt. This is not the pre-RAM
  delay implementation and does not establish a 100 MHz TSC.

Existing physical Link evidence records fast TSC calibration at 1795.892 MHz
and refined calibration at 1795.920 MHz, under a different firmware revision.
The separately published Dell same-CPU report contains MSR CE value
`00080815e0011700`, whose bits 15:8 are 23. Neither observation establishes
the original Link firmware's complete MSR value. Importing the Dell register
or treating a measured frequency as an exact reset constant is unjustified.

Next work must establish the applicable Intel clock/MSR semantics and a
coherent virtual time domain for TSC and timers, including lifecycle behavior.
Instruction count alone is not elapsed platform time. The original firmware
runner still stops explicitly at RDTSC; this audit adds no clock callback,
guest modification, or firmware-stage transition. Source linkage and extraction
assertions passed; no device code changed and no full suite was rerun.

### Elapsed-time TSC and original timestamp transport

The subsequent clock implementation uses Intel SDM Volume 3B 253669-087US,
sections 19.17, 19.17.1 and 21.7.3.1: RESET clears the counter, an invariant
TSC advances at a fixed rate, and Ivy Bridge's nominal rate is the platform
ratio times 100 MHz. Source hashes and limitations are recorded in
`link-tsc-inventory.json`. The preceding source-only inventory is historical.

The bounded software fixture selects a nominal ratio of 18 (1.8 GHz), inferred
from the published physical Link calibration near 1.796 GHz. This is a declared
virtual-clock choice, not an observed Link MSR value or a reproduction of its
physical oscillator tolerance. The Dell ratio is not imported. MSR CE remains
unsupported; a future implementation must agree with this clock and establish
the other fields separately.

Windows QPC supplies elapsed time since fixture reset, converted to nanoseconds.
The counter uses an absolute epoch so repeated reads cannot accelerate it or
lose fractional ticks. Split integer arithmetic preserves modulo-64 wrap without
overflow before division. Backward time and host conversion overflow fail
explicitly. Host scheduling and diagnostic output consume elapsed time; this is
not cycle-accurate execution. The fixture has no pause, migration, INIT or
multi-CPU lifecycle, and no new RDMSR/WRMSR or CPUID responses are supplied.
Future LAPIC/device timers must share a coherent time domain.

The component test failed before the implementation existed, then passed
fractional, reset, rollback and wrap checks, including all 255 nonzero ratios
against independent 128-bit arithmetic. The original-image test verifies that
the bootblock executes RDTSC and retains exactly its returned value in the host
and SATA scratchpads. Short runs usually have zero in the high word; this is
not evidence of a nonzero high-word guest transfer. The unchanged original AP
hash is verified before and after execution.

The next explicit stop is the LPC CF8 selection `8000f8dc` at `fffffa94`, with
CPU state unchanged on rejection. POST 01 and 10 occur. This reaches the same
chipset boundary previously observed in the separate WHP probe; it is not a
firmware-stage transition, verified firmware boot, or Link kernel handoff.
Exact run evidence is in `logs/link-firmware-tsc.json` and the adjacent log.

The full native Windows suite completed with exit 0 and the final success
marker in `logs/native-suite-link-tsc.log` (exit recorded in the adjacent
`.exit` file). Independent code review found no actionable correctness defects.
Existing CPU tests separately exercise nonzero RDTSC high bits; the original
image run establishes the narrower transport result described above.

### LPC BIOS_CNTL and functional SPI ROM reads

The next implementation connects the original byte-wide BIOS_CNTL access at
00:1f.0 DC to a separate Intel immutable-ROM read model. Intel 326776-003,
section 13.1.33 (printed page 489), supplies reset value 20h and SRC bits 3:2:
demand caching, uncached reads with invalidation, or caching with prefetch.
Reserved mode 11 is rejected. The documented 64-byte demand line is modeled;
two retained buffers and next-line prefetch are explicit software policies,
not claims about physical chipset capacity, replacement or cycle timing.
Source hashes and scope are in `link-spi-rom-inventory.json`.

Both instruction fetches and data reads from the fixture's top ROM mapping
now traverse this model. Entering uncached mode invalidates both buffers and
bypasses them. Cached modes retain fetched bytes; prefetch performs a real,
synchronous backing-ROM read only when the next complete line exists. Demand
and prefetch counters make those effects inspectable. The backing image stays
immutable. The existing AMD ROM behavior is unchanged.

The supported register access is one byte. TSS writes are ignored because it
is read-only, and its state remains zero without a top-swap backend. Attempts
to change SMM_BWP, BLE or BIOSWE, or write nonzero reserved bits, stop without
mutation. No protection, flash-writing, SMI, reset or top-swap operation is
silently accepted. Unsupported PCI selections still fail explicitly.

The unit test covers all valid modes, invalidation, crossing/final-line reads,
repeated cache hits, invalid widths, rejected state changes and source-data
preservation. The original-guest test was first run expecting the new stop
and failed against the previous fixture. After implementation it verifies
the original read of 20h, final value 28h, and nonzero demand, prefetch and hit
counts alongside the existing timestamp/scratchpad and image-hash checks.

The unmodified bootblock proceeds through the BIOS_CNTL write and stops on
CF8 selection `8000f8f0`, at `fffffac3`, before accessing RCBA. This is still
within bootblock; no stage transition or firmware-to-kernel handoff is claimed.
The next step requires RCBA decoding and the documented GCS/SPI interfaces,
with the descriptor derived from the original image rather than fixed return
values. A preserved copy of the current guest evidence is recorded in
`logs/link-spi-rom-guest.json` and its adjacent log.

The full native Windows suite completed with exit 0 and the final pass marker
in `logs/native-suite-link-spi-rom.log`; the adjacent `.exit` records the code.
Independent review found no actionable correctness defects. The preserved guest
report additionally verifies the exact unsupported result and RCBA selection.
These checks establish the implemented read-policy contract, not full chipset
compatibility or firmware-stage completion.

### RCBA configuration and first root-complex access

Intel 326776-003 section 13.1.40 defines RCBA at D31:F0 F0-F3: reset zero,
base bits 31:14, enable bit 0, and a 16 KiB decoded range. The new shared
helper implements DWORD configuration reads/writes and enabled range decoding.
Reserved nonzero bits and unsupported widths reject without mutation. Relocating
the base removes the old decode; disabling it removes the range while retaining
the configured base. The fixture rejects enabled collisions with its ROM and
APIC mappings instead of choosing an undocumented priority. Source hashes and
limits are in `link-rcba-inventory.json`.

The original bootblock selects the register and writes FED1C001h. Its subsequent
read at FED1F410h resolves to offset 3410h, the GCS register. The fixture stops
there explicitly, at instruction FFFFFAD3h, with X86_FW_MEMORY and unchanged CPU
state. This is a host diagnostic stop, not an emulated guest exception. No GCS
value is returned, no firmware check is bypassed, and no stage transition occurs.

Sections 10.1.43 and its continuation establish that GCS reset contents include
board straps. Bit 2 is Reserved Page Route, which routes POST-related I/O to LPC
or PCI with separate shadowing. It is not a generic reset control. Supplying a
whole GCS value requires a justified strap profile; implementing its later write
also requires the affected routing/state behavior. Those interfaces remain
unsupported, along with the other registers inside the new address range.

The component test covers reset-disabled state, enable/disable, relocation,
reserved-bit/width rejection, the last mapped byte, boundary crossing, oversized
reads and the top of 32-bit physical space. The original-image test failed at the
old RCBA-selection stop before fixture integration, then passed after integration.
It now checks the decoded offset and exact stop result, in addition to the
preserved original firmware hash, timestamp, scratchpads and ROM read modes.
Independent review found no actionable defects. The collision guard is inspected
but not directly unit-tested; CPU atomicity does not imply rollback of fetch-cache
statistics. Preserved run evidence is in `logs/link-rcba-guest.json` and its log.

The full native Windows suite completed with exit 0 and the final pass marker
in `logs/native-suite-link-rcba.log`, with the exit code in the adjacent `.exit`
file. This verifies the added decoding regression and preserved compatibility
checks, not GCS semantics, a bootblock handoff, or a complete Link platform.

### Published evidence for the No Reboot strap

The preserved physical Link kernel log supplies a useful behavioral observation:
lines 650-653 report vendor-support=0, a version-2 Panther Point TCO watchdog,
and successful initialization. The logged kernel is Fedora
3.17.7-300.fc21.x86_64. Its exact-version source RPM was obtained from the official
Koji package archive. Both watchdog sources extracted from its Linux 3.17 base
archive match the stable 3.17.7 sources byte for byte. Neither the decompressed
stable patch nor any of the 74 Fedora patches references either driver filename;
the package spec contains no iTCO-specific modification. Artifact URLs and
hashes are recorded in `link-noreboot-evidence.json`.

The version-2 driver's initialization clears GCS bit 5 and reads it back. If
it remains set, initialization fails when the vendor check is enabled. Vendor
mode 0 enables that check; only mode 1, for an old Supermicro board, bypasses it.
Intel's GCS definition says that software cannot clear this bit when the SPKR
No Reboot strap is high. Thus the recorded Link unit supports the inference
that this strap is low, conditional on the logged driver following the audited
source. This is behavioral evidence, not a raw GCS register readout.

Crucially, initialization then sets NR again to prevent unwanted watchdog
reboots. The matching published coreboot early-init source also sets NR later.
An observation of NR=1 after boot would therefore not contradict a low reset
strap. Neither write alone establishes the strap level.

The source RPM was pinned by SHA-256 after retrieval over official Koji HTTPS;
no independent RPM-signature verification or full Fedora rebuild was performed.
The physical log uses a different firmware revision from the original recovery
AP image and does not identify every board revision. This evidence does not
establish all Link variants, the Boot BIOS Strap field, a complete GCS value,
or functioning TCO reset/SMI delivery. It narrows the profile work needed for
the GCS model without supplying a speculative value to the guest.

No emulator behavior changed in this source audit. The existing explicit GCS
stop remains; no full Windows suite was rerun for this evidence-only update.

### Explicit GCS profile and POST routing

The subsequent model selects SPI boot and a low No Reboot strap explicitly.
Google's pinned Link firmware-update instructions describe booting Link with
an EM100 SPI flash emulator; the original AP also contains the Intel descriptor
already inspected. SPI selection is consistent with that documented boot path.
The low NR input uses the bounded watchdog inference above, including its
board-revision and source/binary limitations. Combining these inputs with the
documented reset defaults gives GCS=00000C00h. This is a computed profile value,
not a claimed physical whole-register capture. Source URLs, hashes and scope
are recorded in `link-gcs-inventory.json`.

GCS DWORD reads and RPR (bit 2) writes now work through the RCBA mapping.
All changes to other fields reject before mutation until their backends exist.
The POST transport forwards byte writes to a bus-selected diagnostic sink and
then updates that bus's shadow. LPC and PCI shadows are separate for all eight
documented ports, and aliases 90h/94h/95h/96h/98h/9Ch/9Dh/9Eh always use LPC.
Unwritten shadow reads stop rather than return an assumed reset value.
Failed forwarding leaves the shadow unchanged under the callback's atomic
rejection contract. The sink logs bus-tagged transactions synchronously; it is
not a complete LPC EC or PCI bridge.

The immutable-ROM and APIC read paths remain separate from the new synchronous
GCS MMIO write callback. That callback rejects all unsupported register writes,
including SPI descriptor observation. There is no implementation of watchdog
timeouts, SMI/reset delivery, BILD locking, top swap, error routing, alternate
access mode, shutdown policy, FLR capability selection, or warm-reset domains.
Those omissions are not hidden by accepting changes to their GCS fields.

Component tests first failed without the implementation, then passed checks
for every port/alias pair, independent shadows, routing changes, callback
rejection, invalid widths/addresses and unsupported GCS controls. The updated
original-image test likewise failed at the previous GCS stop before integration.
It now observes the original read/write of C00h, retained LPC POST80 value 10h,
and an unwritten PCI POST80 shadow. The firmware next attempts DWORD 1000h at
FDOC, physical FED1F8B0h, offset 38B0h. It stops explicitly at FFFFFAE6h with
unchanged CPU state. No firmware binary was modified and no stage transition
is claimed. Preserved evidence is `logs/link-gcs-guest.json` and its log.

The full native Windows suite completed with exit 0 and its final pass marker
in `logs/native-suite-link-gcs.log`, with the exit code in the adjacent `.exit`
file. Independent review found no actionable implementation or evidence-wording
defects. These results establish the narrow GCS/POST contract and preserved
regressions, not complete chipset behavior or original firmware handoff.

### Loaded SPI descriptor observability

Intel 326776-003 sections 5.25.1.2 and 5.25.2 define descriptor mode and the
signature at flash offset 10h. Sections 22.1.23-24 define FDOC/FDOD, and section
22.1 locates SPIBAR at RCBA+3800h. A pinned flashrom source independently maps
section 0 indices 0-3 to signature/FLMAP0/FLMAP1/FLMAP2, and section 1 indices
0-2 to FLCOMP/FLILL/FLPB. The existing Link-era ifdtool evidence supplies the
component-base extraction. Sources and hashes are recorded in
`link-descriptor-model-inventory.json`.

The fixture now constructs an already-loaded observability snapshot from the
original AP bytes. It validates the signature and supported component-section
bounds, then copies the supported words into controller state. This does not
validate every descriptor field or initialize all descriptor-controlled devices.
FDOC selects a supported word; FDOD reads that snapshot rather than returning
a fixed Link constant or fetching mutable flash bytes on each access. Failed
loads and unsupported selections leave the previous model state unchanged.

This is deliberately not a reset/pre-load-phase model: Intel lists FDOD reset
default zero, whereas this loaded snapshot with FDOC=0 exposes the descriptor
signature. No power-sequencing or descriptor-reload lifecycle is claimed.
Only aligned DWORD FDOC/FDOD accesses are implemented. The physical chipset
also supports byte and word accesses; those remain unsupported here, rather
than being described as architecturally invalid. Region/master sections,
out-of-range indices, reserved bits and FDOD writes also stop explicitly.

The component test first failed without the implementation, then passed with
a synthetic component base different from Link's, all seven supported words,
snapshot persistence across backing changes, explicit reload, and atomic
rejection. The original-firmware test failed at the prior FDOC-write stop before
integration. It now derives the expected component word from the pinned image,
observes FDOC=1000h and FDOD=49300024h, and checks the original instructions'
extraction of selector 1 into ESP. The AP hash remains unchanged.

Execution next stops on a byte read at FED1F893h (software-sequencer control),
instruction FFFFFAFCh, with unchanged CPU state. The selector result does not
establish SPI clock operation, sequencing, flash protections, or a firmware-stage
transition. Preserved evidence is in `logs/link-descriptor-guest.json` and its
log. Independent review found no actionable defects and identified the reset
phase distinction recorded above.

The full native Windows suite completed with exit 0 and its final pass marker
in `logs/native-suite-link-descriptor.log`; the adjacent `.exit` records the
code. This verifies the descriptor-observation subset and preserved regressions,
not physical SPI timing, protection enforcement or firmware-stage completion.

### Software-sequencer clock configuration

Intel 326776-003 section 22.1.19 gives SSFC reset F80000h. Its high byte at
SPIBAR+93h must retain upper bits F8h, while selectors 0, 1 and 4 choose nominal
20, 33 and 50 MHz for software-sequenced cycles. Ordinary READ always uses
20 MHz. The model implements that byte and a clock-policy/duration helper;
other SSFC accesses, including cycle start, remain unsupported. Source hashes
and precise limits are in `link-spi-clock-inventory.json`.

The duration helper computes a ceiling to whole nanoseconds from a requested
number of clocks, checks overflow and leaves output unchanged on failure. It
does not advance time, generate SPI edges, shift data, schedule a deadline or
report completion. It is a policy for a future sequencer, not evidence of an
executed SPI transaction or exact oscillator frequency. Memory-mapped ROM fetches
and hardware-sequenced transactions use separate clock policies.

FLOCKDN is supplied by the caller, so this helper does not invent a separate
security latch. A locked write leaves the selector unchanged. The fixture uses
the documented unlocked reset state and still rejects all HSFS writes; those
writes must be connected to shared controller lock state when implemented.
No lock lifecycle or protection enforcement is claimed here.

Component tests first failed without the implementation, then passed all three
selectors, required upper bits, lock inhibition, wrong access rejection, the
ordinary-READ override, rounding, zero clocks and overflow. The updated guest
test likewise failed before fixture integration. The original bootblock now
reads F8h and writes F9h, retaining the required bits and applying selector 1
from its original descriptor. The test checks that actual write against the
image-derived selector and verifies nominal 33 MHz versus 20 MHz ordinary READ.

Execution stops next at FFFFFB19h on a DWORD write of 4 to FED1F400h, RCBA offset
3400h. The original image remains unchanged. This is still bootblock execution;
no firmware-stage handoff or completed SPI cycle is demonstrated. Preserved
evidence is in `logs/link-spi-clock-guest.json` and its log. Independent review
found no actionable implementation defects.

The full native Windows regression suite completed with exit 0 and its final
success marker in `logs/native-suite-link-spi-clock.log`; the adjacent `.exit`
file records the result. This validates the covered regressions, not a Link
firmware handoff, AHCI driver binding, verified root mount or desktop.

### Next access: RTC bank configuration

The unchanged image's DWORD write of 4 at FFFFFB19h targets RCBA+3400h.
Intel 326776-003 section 10.1.41 identifies this as the RTC Configuration
register, reset zero, with upper-bank enable in bit 2. The published Link
southbridge bootblock at commit 4bef46f6aa2be4e5ede97541673685ff6e1c3795
ends with the matching `RCBA32(RC) = (1 << 2)` operation. This is not a
generic root-complex control or reset request.

`link-rtc-contract-inventory.json` pins the original instruction bytes and
source hashes. A fresh `test_link_firmware_tsc.py` run reproduced the explicit
stop. Static decoding shows CPUID leaf 1 at FFFFFB23h after this write;
that instruction has not executed in this fixture. The published CPU bootblock
uses the result to select its configurable-TDP initialization path. Neither a
successful RTC write nor a CPU profile may be inferred from this static trace.

Sections 13.6.1 and 5.11.3 define the effects that an implementation must expose:

- Two 128-byte banks, with time/control registers occupying the lower bank's
  first 14 bytes. Upper-bank bytes are SRAM, not duplicated time registers.
- Ports 72/73 and 76/77 address the upper bank when enabled; when disabled,
  they alias the standard bank's index/data ports. Ports 74/75 also alias
  the standard bank, subject to the documented index-read rules.
- RC bits 3 and 4 lock offsets 38h through 3Fh in the respective banks.
  Locked writes have no effect; locked reads have undefined data, so the
  emulator must not expose the protected bytes or assert a hardware value.
  Ordinary writes cannot clear a lock; a hard reset unlocks it.
- Battery-backed RAM contents must have their own lifecycle. Section 5.11.5
  says BIOS observes RTC power status and manually clears the array after
  RTCRST; resetting controller state must not silently zero persistent RAM.

The current Windows harness has only a 128-byte CMOS array and the firmware
fixture has no RTC port handlers. A configuration-only success response would
not supply the bank-access contract. The next implementation should couple RC
state to a reusable bank/address/lock model, test aliasing before and after UE,
independent contents, irreversible locks, reset retention, and rejected access
atomicity, then bind it into the firmware fixture. Clock/calendar operations
must remain explicit dependencies until modeled. Port 74 bit 7 is described
inconsistently between sections 13.6.1 and 13.7.2; do not infer support for that
read from nearby index definitions. Alternate-access mode is also separate.

This is a source and control-flow audit only. Device code did not change and
the full Windows suite was not rerun for this audit. Original firmware handoff
and Link storage gates remain unproven.

### RTC SRAM bank implementation

`intel_rtc_ram.h` now binds RCBA+3400h to the corresponding SRAM bank and
indexed I/O behavior in the software firmware fixture. Disabled upper ports
alias the lower bank; enabling UE exposes independent upper-bank contents.
Both banks' 38h–3Fh locks are sticky until the explicit system-reset operation.
Locked writes are dropped and locked reads stop as unsupported, rather than
returning protected data or claiming a documented value for undefined data.

RAM validity is tracked per byte. A newly constructed fixture has unknown RAM,
not an asserted all-zero hardware reset image. Writes establish valid contents.
System reset resets configuration and lower index/NMI-mask state while retaining
RAM and validity; the upper index remains unknown until selected. This is not
RTCRST, a complete reset-domain model, or persistence to disk. Standard-bank
time/control registers, index reads, Alt Access mode, and RTC interrupt/time
generation remain unsupported. NMI mask writes are recorded; there are no NMI
sources or delivery semantics in this fixture. The production WHP CMOS model
has not yet been migrated to this helper.

Component tests failed before implementation, then passed bank separation,
all SRAM bytes, aliases, lock ranges and boundaries, dropped writes, sticky
locks, system-reset retention, and unchanged state on rejected operations.
The original-firmware test also failed before integration. With integration,
the unmodified bootblock writes RC=4 and now stops at CPUID leaf 1 at FFFFFB23h
with unchanged CPU state. This confirms the configuration write executes; the
bootblock has not exercised SRAM I/O, completed CPU initialization or handed
off to another firmware stage. SRAM I/O is component-test evidence only.

Independent review found no actionable defects. The full Windows suite finished
with exit 0 and the final success marker in `logs/native-suite-link-rtc-ram.log`;
the adjacent `.exit` file records the result. Preserved original-image and
executable hashes and the trace are in `logs/link-rtc-ram-guest.json` and its log.
This does not certify firmware handoff, Link disk discovery or a desktop.

### Bounded target CPUID leaf 1

`link_target_cpuid.h` supplies a target-hardware leaf-1 profile for the reset
diagnostic. This is an explicit inference from the published matching i5-3427U
observation, independently matched to Link's published 306A9h signature. It is
not a captured original-Link cold-reset CPUID dump. The raw reference, Link
hardware log, Intel definitions and transformations are pinned in
`link-target-cpuid-inventory.json`.

The observed OSXSAVE bit is removed and derived from live CR4. MONITOR is kept
enabled under its documented reset default; the fixture accepts no MISC_ENABLE
writes. APIC ID and enable state must match the existing BSP-ID0 reset model.
Other leaves, expanded CR4 states and different APIC configurations reject
without changing output. Leaf 1 does not interpret input ECX as a subleaf.
The observed addressable logical-ID capacity remains 16; it is not replaced
with the number of currently instantiated CPUs.

This resolves a distinction in the earlier profile discussion: the modeled
target's advertised hardware capabilities and the interpreter's implemented
instruction set are separate. The profile does not certify that the latter
is complete. Missing instructions and MSRs continue to stop the emulator;
they are not acknowledged, skipped, or converted into invented successful
results. No full MISC_ENABLE snapshot or other Dell MSR state is imported,
and this profile must not be used as a WHP execution-capability ceiling.

Component tests and the original-firmware regression both failed before their
implementations and passed afterward. The original CPUID at FFFFFB23h receives
EAX=1, ECX=1Bh and live CR4=200h, and returns
306A9h:00100800h:77BAE3FFh:BFEBFBFFh. The unchanged bootblock performs its
CPU-revision comparison and now stops explicitly at FFFFFB38h, reading
MSR_FLEX_RATIO (194h). No value for that register is supplied.
`logs/link-target-cpuid-guest.json` and its log preserve this execution and
the original-image/executable/output hashes. Independent review found no
actionable defects. This is a conditional target-profile integration result,
not proof of complete hardware equivalence or a firmware-stage handoff.

The full Windows suite completed with exit 0 and its final success marker in
`logs/native-suite-link-target-cpuid.log`; the adjacent `.exit` records the result.
The passing suite does not certify complete Intel hardware equivalence, a
firmware handoff, Link storage discovery or a graphical desktop.
