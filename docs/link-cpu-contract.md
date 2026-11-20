# Link CPU contract: IA32_MISC_ENABLE prerequisite

Status: partial register component, not an implemented CPU profile. The Link loader
currently exposes the AMD host identity and stops before AHCI discovery.

## Published model and register evidence

The [microcode signature interface investigation](link-microcode-interface.md)
records direction-specific action-list rejection and actual nonzero 8Bh write
behavior. A dedicated read exit exists; write-state ownership remains unresolved.

The physical Link evidence in [link-pci-evidence.json](link-pci-evidence.json)
identifies family 6, model 3Ah, stepping 9. It is not a CPUID/MSR dump and used
replacement firmware. Do not infer the original Google firmware's register
state from it.

Intel SDM volume 4, **335592-072US, May 2020**, section 2.12 (printed 2-194,
PDF page 210) explicitly assigns model 06_3AH to tables 2-20, 2-21, 2-22 and
2-25. Table 2-20 defines 1A0h on printed 2-168/169 (PDF pages 184/185);
table 2-2 supplies referenced semantics on printed 2-14 through 2-16.
[Publisher PDF](https://www.intel.com/content/dam/develop/external/us/en/documents-tps/335592-sdm-vol-41.pdf).

Local PDF: `downloads/intel-sdm-vol4-335592.pdf`, 7,780,568 bytes, SHA-256
`fc0812277c824ce3e199b79c649141c997bb36966d6a3ed2fb733d84606fbd01`.
Extracted text is `downloads/intel-sdm-vol4-335592.txt`; PDF page numbers are
one-based. These are architectural definitions, not an observed Link value.

| Bit(s) | Meaning / dependency |
| --- | --- |
| 0 | Fast strings; documented enabled default |
| 7 | Performance-monitoring availability, read-only |
| 11, 12 | BTS / PEBS unavailability, read-only |
| 16 | SpeedStep enable, package scope; CPUID.1 ECX[7] prerequisite |
| 18 | MONITOR control; CPUID.1 ECX[3] and MONITOR/MWAIT #UD behavior |
| 22 | CPUID maximum limiting; enabled value reports maximum 2 |
| 23 | xTPR message disable; CPUID.1 ECX[14] prerequisite |
| 34 | XD disable; affects CPUID.80000001 EDX[20] |
| 38 | Turbo disable, package scope; affects CPUID.6 EAX[1] |

Do not import bit 3's thermal-control definition from an unrelated CPU table:
table 2-20 marks bits 6:1 reserved. Bit 17 is reserved in table 2-2. The manual
does not supply one complete firmware-handoff value for the selected Link image.

## Implementation constraints derived from this evidence

The original pinned `early_init_intel` reads 1A0h, may clear bit 22, and checks
bit 0. Its immediate access pattern is narrower than the register contract.
Implementing only those observed reads would leave later writes and dependent
CPUID results unspecified. See [loader evidence](link-loader-probe.md) for
the exact original source revision and hashes.

Before attaching a model to the original guest:

1. Define supported CPU features and backend execution behavior together.
   Reserve separate package/thread state even if the first profile has one VP.
2. Establish initialization separately for cold reset and direct-kernel
   firmware handoff. A direct-loader state is a declared virtual-platform
   configuration; it is not evidence that the original firmware established it.
3. Couple accepted writes to CPUID and instruction behavior. In particular,
   changing bit 18 requires actual MONITOR/MWAIT handling, and changing bit 34
   requires examining the EFER/paging contract, not only hiding a CPUID flag.
4. Preserve read-only and reserved fields according to model-specific rules.
   An unimplemented transition must stop explicitly; do not invent #GP as a
   substitute for a supported hardware transition.
5. Keep the #GP handling boundary narrow: confirm active profile, vector/error,
   CPL, instruction bytes, MSR index and operand registers before emulation.
   Unrelated faults must retain their architectural outcome. Validate 32-bit
   and 64-bit paths, instruction-fetch boundaries, and state preservation on
   rejected operations before integrating into the runtime.

The native capability probe demonstrates default #GP(0) for 1A0h and a usable
dedicated read exit for 8Bh. This makes exception handling a possible mechanism
for 1A0h, not proof of correct emulation. No fabricated reset value, microcode
revision, or Intel CPU identity has been added. L1/L2/L3 remain open.

## Exception-delivery prerequisite

`vmm/tests/test_whp_exception_delivery.c` compares native and intercepted then
reinjected #GP delivery in separate WHP partitions. Synthetic CPL0 guests in
32-bit protected mode and 64-bit long mode install real GDT/IDT entries and a stack. Their exception
handler halts so the test can inspect the hardware-created frame.

Two faults are covered: RDMSR of DEADBEEFh (#GP error zero), and loading DS with
an out-of-range selector (#GP error 20h). The intercepted path copies the error
code into a pending exception event without advancing RIP or altering GPRs.
Both paths must enter the guest's handler, preserve input registers, and produce
identical error/EIP/CS/EFLAGS frames. Observed saved EFLAGS is 10002h, including
RF; the nonzero error code is preserved. A repeated exception exit, wrong
handler, wrong frame, changed operand register, or timeout fails the test.

This uses Microsoft's documented
[exception exit](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/virtualprocessorexception)
and [pending exception event](https://learn.microsoft.com/en-us/virtualization/hyper-v-on-windows/tlfs/datatypes/hv-x64-pending-event)
interfaces. The native Windows suite compiles it with warnings as errors and
runs it with a ten-second process deadline. No original guest software is
modified; no MSR is emulated by this test. Privilege-level changes, IST stack
switches, other vectors and exception collisions remain untested. This evidence
supports a future narrow #GP handler; it is not a production exception bridge.

Validation on 2026-11-19: focused execution passed, then the full native Windows
suite completed with exit 0. Evidence is preserved in
`logs/native-suite-exception-delivery.log` and its `.exit` file. This confirms
the existing regressions and the new protected-mode delivery test, not an
implemented Intel profile or a new original-guest boot milestone.

The long-mode extension uses PML4/PDPT/PD paging, a 64-bit code descriptor and
16-byte IDT gates. It deliberately starts with RSP=F07h. The handler must see
RSP=ED0h and a six-qword frame containing error code, RIP, CS, RFLAGS, original
RSP=F07h and SS=10h. This checks alignment and unconditional stack-state saving
against Intel's [64-bit exception-frame specification, section 6.14.2](https://cdrdv2-public.intel.com/812386/253668-sdm-vol-3a.pdf).
Native and reinjected frames must match in full for both fault types. Nonzero
upper halves in RAX/RCX/RDX must survive both paths. Across the two CPU modes,
two fault types and two delivery paths there are eight independent partitions.

The final version including upper-register preservation passed the full native
Windows suite on 2026-11-19, exit 0, recorded in
`logs/native-suite-long-exception-delivery.log` and its `.exit` file. This
extends fault-delivery evidence to long mode; runtime CPU/MSR behavior and
Link's three storage gates remain unchanged.

## Stateful CPUID-limit component

`vmm/include/intel_misc.h` and `vmm/src/intel_misc.c` implement an unattached,
partial 1A0h state owner. Initialization requires an explicit register snapshot
and basic CPUID maximum (supported range 3..255). There is no baked-in physical
Link value, hardware reset value or firmware-handoff claim. Initialization
rejects reserved bits using the model-specific table, but cannot validate the
caller's other CPU feature implementations; that remains a profile-owner duty.

Reads return the retained snapshot. Only transitions of bit 22 are implemented:
the leaf-0 helper returns 2 while limited and the configured maximum when
unlimited. It requires the caller's original, unmodified maximum so inconsistent
CPUID providers fail explicitly. It does not dispatch other leaves or establish
out-of-range-leaf behavior. Same-value writes are harmless; changes to any other
bit return `INTEL_MISC_UNSUPPORTED` with the old state intact. This is an
emulator stop, **not** an architectural #GP result or proof that hardware would
reject the write. No backend state needs changing for the implemented field.

Tests exercise the pinned original kernel's read/modify/write algorithm as a
host-side sequence, restoring and reapplying the limit, unsupported changes to
each other bit, invalid initialization, output preservation and an aliased
output that could otherwise corrupt the configured maximum. They use a labeled
synthetic snapshot, not a claimed physical Link observation. The tests failed
to link before implementation, then compiled with warnings as errors and passed.

Runtime attachment still requires a complete CPUID provider, ownership of all
the snapshot's advertised features, and an MSR instruction/exception bridge.
The component is deliberately absent from `windows.c`; no original guest has
executed it and no Link storage gate has been crossed by this change.

Validation: the full native Windows suite completed on 2026-11-19 with exit 0,
preserved in `logs/native-suite-intel-misc.log` and `.exit`. Independent read-only
review found no blocking issues within this partial scope. That run covers
the synthetic kernel-sequence snapshot and individual unsupported bit changes.
Its suggested all-fields snapshot coverage was subsequently added alongside
the explicit opaque-bit preservation tests below.

## WHP execution of the register transition

`vmm/tests/test_whp_intel_misc.c` executes a synthetic long-mode instruction
sequence using CPUID, RDMSR and WRMSR. It starts from the explicitly synthetic
snapshot 401801h, saves CPUID's limited maximum, clears bit 22 through actual
guest instructions, saves the restored maximum and reads back 1A0h. A test-only
exit loop connects these operations to `intel_misc`. On the tested host, the
guest records 2 then 13, and register readback 1801h.

The test uses [WHP CPUID access exits](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/cpuidaccess)
and checks the default vendor-register outputs remain unchanged. It does not
claim an Intel CPU identity or a coherent complete CPUID profile. It only asks
for leaf 0. Code is an immutable bounded fixture with known identity mappings;
its decoder must not be copied into production as an arbitrary guest-RIP reader.

Three independent partitions check:

- Successful transition and guest-visible readback, with exact exit counts.
- A write changing unsupported bit 0 stops at WRMSR without advancing RIP,
  changing the retained state, injecting #GP or executing the following HLT.
- An unrelated DEADBEEFh MSR read is reinjected as #GP(0). The guest's actual
  IDT handler executes, and its six-qword frame preserves the faulting RIP and
  original stack state.

The native suite compiles this test with warnings as errors and uses a ten-second
process deadline plus a bounded exit loop. This is execution evidence for the
register component and test-only dispatch, not original ChromeOS integration.
`windows.c` remains unchanged and no Link storage gate is established.

Validation on 2026-11-19: focused execution and the full native Windows suite
passed (exit 0), recorded in `logs/native-suite-whp-intel-misc.log` and `.exit`.
Read-only review found no blocking issue within fixture scope. This integration
test checks the exception error/RIP/CS and saved SS:RSP fields; full-frame
comparison including saved RFLAGS and handler RSP remains the responsibility
of the separate `test_whp_exception_delivery.c` regression.

## Translated instruction fetch

`vmm/src/whp_fetch.c` replaces direct RIP-as-RAM indexing in the WHP register
fixture. The caller supplies a linear address; the helper translates each of
1..15 bytes through [WHvTranslateGva](https://learn.microsoft.com/en-us/virtualization/api/hypervisor-platform/funcs/whvtranslategva)
with execute validation and then checks the physical address against the
owner's GPA-zero RAM backing. It copies to the caller's output only after all
bytes succeed. Overflow, output/RAM overlap, translation failure and physical
bounds failure leave output untouched. No page-table-update flag is requested.

The ownership contract requires a stopped VP and stable mappings/backing. This
is a RAM fetch helper, not an MMIO reader; it does not calculate CS:RIP, decode
prefixes, classify faults or decide whether to emulate an MSR. The long-mode
fixture uses RIP as its linear address and still supports only its explicit
unprefixed instruction sequences. `windows.c` remains unattached.

`test_whp_fetch.c` uses real four-level paging with 4 KiB pages. Adjacent virtual
pages map to nonadjacent physical pages, with poison bytes in the intervening
physical page to expose accidental contiguous reads. Checks cover a two-byte
opcode and a 15-byte span crossing the boundary, a missing second page, an NX
page, backing-size truncation, invalid counts, address overflow and overlapping
output. A one-byte fetch at the final valid byte succeeds. Failed operations
preserve the entire output buffer; all fetches preserve the RAM snapshot and
the checked paging registers/RIP. The existing three-case WHP register test
also passes with this fetch implementation.

Validation on 2026-11-19: full native suite exit 0, retained in
`logs/native-suite-whp-fetch.log` and `.exit`; read-only review found no blocking
issues within the ownership contract. NX denial is tested at the first byte;
missing-page and backing-bound failures cover failure after a successful byte.
No original Link guest or production runtime uses this helper yet.

## Qualified MSR instruction decoding

`intel_misc_decode.h/.c` now classifies the fault before any MSR state access.
An explicitly enabled profile, CPL0, hardware #GP with valid zero error code,
and low ECX equal to 1A0h are required. Candidate decoding supports 64-bit long
mode only; the caller must supply authoritative mode/event state and keep code
stable. The WHP fixture establishes EFER.LMA and a long-mode CS explicitly.

The only emulated encodings are unprefixed RDMSR (0F32) and WRMSR (0F30), per
Intel's [RDMSR](https://www.intel.com/content/dam/www/public/us/en/documents/manuals/64-ia-32-architectures-software-developer-vol-2b-manual.pdf)
and [WRMSR](https://cdrdv2-public.intel.com/843855/334569-sdm-vol-2d-dec-24.pdf)
instruction entries. High RCX bits do not select a different MSR. A bounded
prefix scan identifies prefixed MSR candidates but does not implement their
semantics: those candidates stop as unsupported. Other instructions and unrelated
faults remain unrelated; fetch errors and invalid/unsupported candidates stop
without publishing a decoded instruction. No rejection advances RIP or mutates
MSR state. Scanning is capped at 15 bytes and checks address arithmetic.

Host tests cover read/write decoding, qualification without fetching unrelated
events, high RCX bits, non-MSR instructions, prefix classes, overlong scans,
missing bytes, unsupported modes, missing error metadata and RIP overflow.
The WHP fixture consumes the reusable decoder and its computed next RIP. Its
fourth partition executes 66h-prefixed RDMSR and requires a stop at its original
RIP with MSR state unchanged. The successful unprefixed transition, unsupported
write and unrelated-fault delivery cases continue to pass. This remains a
synthetic execution fixture; the production runtime and Link profile are not
attached, and prefixed MSR execution is not claimed as implemented.

Validation: full native suite passed on 2026-11-19, exit 0, in
`logs/native-suite-intel-decode.log` and `.exit`. Review found no blocking issues
and suggested making fault-metadata preservation explicit in the fixture.
After adding those assertions and copying the original exception fields into
the pending event, all four focused WHP cases passed again, exit 0
(`logs/whp-intel-decode-reviewed.log`). That final test-only refinement was
validated by the focused run, not a second full-suite run.

## Explicit preservation of observed bit 3

`intel_misc_init_preserved` accepts an explicit preservation mask containing
only bit 3 (or zero). This is grounded in the same-CPU observation recorded in
`link-cpu-reference.json`, not an inferred thermal-control implementation.
The existing strict initializer passes a zero preservation mask and continues
to reject snapshots containing bit 3. Other undocumented bits are not admitted
by the new path.

The selected mask is retained as host model state. Reads preserve the supplied
snapshot, and bit-22 transitions retain the opaque bit. Every attempted change
outside bit 22 still returns unsupported without mutation, including clearing
an initially set bit 3. Explicit strict reinitialization clears the opt-in
policy. No default raw value or original Link firmware state is selected.

Host tests use the published Dell value only to check exact preservation and
rejection. A fifth WHP case uses synthetic 1809h state, not Dell's full feature
configuration, and verifies that actual guest RMW instructions preserve bit 3
while removing the CPUID limit. The other four WHP cases remain enabled.

Review found an output-alias regression: a read into `state.preserved_mask`
could overwrite that mask. A new assertion failed on the old implementation;
the read API now rejects that alias before writing, and the focused host test
passes. No thermal behavior or original-guest compatibility is established.

The host tests also populate all defined fields to verify full-width retained
readback across bit-22 changes. This serialization fixture is expressly not a
coherent complete hardware profile.

Final validation on 2026-11-19: the corrected source, alias regression and
all-fields test passed the full native Windows suite with exit 0, preserved in
`logs/native-suite-intel-preserved-final.log` and `.exit`. The earlier successful
`native-suite-intel-preserved` run predates the alias fix and is retained only
as intermediate evidence. No production Link CPU profile was enabled.

## Additional same-CPU observation

The subsequent [XSAVE backend experiment](link-xsave-probe.md) isolates CET as
the dependency behind two rejected restricted feature configurations on this
host. Disabling CET through WHP permits x87/SSE/AVX-only state, with synthetic
guest save/restore and invalid-XCR0 checks. It does not enable a production Intel
profile.

The later [published Dell i5-3427U reference](link-cpu-reference.md) supplies
CPUID rows and selected MSR observations with different firmware/microcode
provenance. It is not a Link snapshot. In particular its 1A0h bit 3 is set,
while our pinned model table marks that bit reserved. The partial initializer's
zero-reserved-bit policy cannot import that value. Do not generalize that policy
into a claim that real hardware must return zero for every reserved field.
The explicit preservation policy below now supports retaining that observed bit
without assigning it undocumented behavior. It does not select a Link firmware
snapshot; undocumented writes remain unsupported.

## Original firmware MISC_ENABLE write intent

The 2026-11-20 static audit `python vmm/tools/audit_link_firmware_misc.py`
adds original-image evidence beyond the Dell observation. In the hash-pinned
expanded original coreboot stage, the instruction interval at 100275h–1002C9h
establishes EBP=602h, copies it to ECX, and later replaces CX with 1A0h.
Thus the upper half of ECX is zero at the following RDMSR; this is not an
assumption based only on a 16-bit immediate.

| Address | Original operation |
| --- | --- |
| 1002BCh | MOV CX,1A0h |
| 1002C0h | RDMSR |
| 1002C2h | OR EAX,10009h |
| 1002C7h | WRMSR |

The requested transformation is `new = old | 0x10009`: set bits 0, 3 and 16,
preserve the other bits. The published
[configure_misc source](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/4bef46f6aa2be4e5ede97541673685ff6e1c3795/src/cpu/intel/model_206ax/model_206ax_init.c)
contains the same mask. Its revision differs from the original firmware, so the
original bytes establish the write intent; source comments are corroboration,
not proof of bit 3's hardware semantics.

`link-firmware-misc-evidence.json` records hashes and the complete checked
instruction interval. The audit passed. This is not an executed path, exhaustive
write inventory, complete handoff value, or proof of hardware acceptance. In
particular, this read-modify-write cannot establish the preserved bits' initial
values. No runtime state was selected and the full suite was not rerun for this
static audit. It narrows the evidence gap for bit 3 without resolving the
MISC_ENABLE backend contract or signature-register ownership.
