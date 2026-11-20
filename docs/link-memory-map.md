# Link memory-map prerequisites

Intel's publisher URL now serves **326769-004, November 2013**, not the
326769-002 revision reported by some search indexes. The downloaded title page
was checked. The PDF, extracted pages, original stage, published northbridge
source and physical-board log are SHA-256 pinned in
`link-memory-map-evidence.json`. Reproduce the static audit with:

```
python vmm/tools/audit_link_memory_map.py
```

The audit checks eight read sites in the original stage at domain set-resources
entry 101635h: TOUUD high/low, TOLUD, TOM high/low, MEBASE high/low and GGC.
It does not execute these reads. GGC uses the original 16-bit helper; the other
seven use the original 32-bit helper.

## Newly established contract

Datasheet sections 2.5.29–2.5.36, pages 74–79, describe REMAPBASE, REMAPLIMIT,
TOM, TOUUD, BDSM, BGSM, TSEGMB and TOLUD. The inventory records each field's
width, address mask, reset value and lock bit. Address fields start at bit 20;
bit 0 locks writable settings, including itself. The reset domain is Uncore.
TXT adds locking constraints. These facts do not establish which VM lifecycle
events should reset Uncore state.

TOM counts populated physical memory. TOLUD and TOUUD define exclusive upper
decode boundaries, so substituting TOM for either can expose MMIO or reserved
memory as RAM. TOUUD must account for ME stolen memory or reclaimed memory.
The reset values are register defaults, not an initialized memory layout that
can be fed to the original allocator.

The published northbridge implementation also requires MEBASE, GGC, TSEG and
PCIEXBAR inputs, plus legacy and firmware reservations. Its revision
4bef46f6aa2be4e5ede97541673685ff6e1c3795 differs from the original firmware;
the original read sites are checked independently.

## Physical evidence and limits

The pinned 2014 Link board-status log exposes eleven e820 ranges and a
64 MiB MMCONFIG reservation at F0000000h–F3FFFFFFh. It reports replacement
coreboot and Fedora, not Google's original firmware handoff. The audit keeps
the observed ranges as observations; it does not manufacture PCI register
readbacks from them. In particular, the log does not establish lock bits,
individual stolen-memory boundaries, or cold reset state.

The next implementation must connect register programming to actual virtual
memory decode, reservations and lifecycle behavior before invoking the original
allocation/programming sequence. Host-writing child bases or ASSIGNED flags
would bypass that sequence. Broad domain constraints alone remain insufficient.

The initial evidence-only change passed the focused static audit without a
full-suite rerun. Original firmware handoff and Link storage integration remain
unproven.

## Boundary-register component

`vmm/include/intel_dram_boundaries.h` implements the eight documented registers
as an Intel-specific bank. Aligned byte, word and DWORD accesses preserve
unwritten lanes. Reserved bits read zero; writes cannot change them. A write
setting bit 0 commits its address bits and locks the whole register, including
the other DWORD of a 64-bit register. Later writes complete without changing
locked state. Unknown offsets and unsupported access shapes remain rejected.

`intel_dram_uncore_reset` explicitly models the documented Uncore reset event;
it is not wired to guest reboot, AHCI reset or S3. TXT lock state must come from
its owner. The excerpt explicitly establishes TXT locking for five registers.
Writes to BDSM/BGSM/TSEGMB with asserted TXT locking remain unsupported because
their TXT behavior is not established here. This component does not invent a
TXT lifecycle or a cold Link memory configuration.

The boundary predicate reads current TOLUD/TOUUD fields and checks the complete
range against their exclusive upper limits, including overflow and crossing
the low-memory hole. It is only a necessary condition for DRAM decoding. It
does not authorize memory access, translate reclaimed memory, provide backing
storage, or override PAM/SMRAM, ME, graphics, ECAM or other reserved regions.
It deliberately remains separate from the AMD firmware-memory model and is
not attached to the production WHP backend or Link firmware runner yet.

The focused C regression covers boundary changes, split-register programming,
locks, reserved bits, partial writes, explicit reset and rejected accesses.
The build script runs it as part of the full Windows suite. The final device
code passed that suite with exit 0 and the terminal success marker in
`logs/native-suite-intel-dram-reviewed.log` (adjacent `.exit` file). Its wrapper
was confirmed terminal. A subsequent test-only strengthening programs nonzero
high halves before testing all 64-bit locks; the focused test was rebuilt and
passed again. No device code changed after the full suite.

## Normal-DRAM backing view

`intel_dram_view.h` uses the current boundary bank to resolve a normal-DRAM
address to its physical backing bytes. Intel 326769-004 sections 2.3.4.4–5,
pages 27–32, supply the reclaim algorithm. The additional extracted routing
pages are pinned by the static audit. Reclaim subtracts REMAPBASE and adds
TOLUD; it preserves the low twenty address bits. REMAPLIMIT includes the last
MiB, whereas TOUUD is exclusive.

The view requires an MESEG register owner and derives its exclusion on every
access, validating the supported layout against TOM and the backing allocation. A changed
bank is re-evaluated on every access. The low MMIO hole, high gaps, ME storage,
out-of-bounds backing and inconsistent reclaim window sizes cannot return a
pointer. Transfers spanning discontinuous direct/reclaimed backing are
unsupported rather than silently copied through one interval.

A mandatory platform callback must approve the complete logical and physical
range, including access direction. Translation does not replace board-specific
PAM/SMRAM, graphics, ECAM, initiator/DPR, or other permission checks. No callback
means no pointer. The platform must keep bank, backing and policy stable during
resolution and throughout use of the returned pointer; callers must not cache
it across configuration changes. A failed resolution must not fall back to flat
RAM. MMIO dispatch, cache behavior and architectural faults remain outside this
component.

The tests modify actual backing bytes through the view, compare direct and
reclaimed locations, reprogram the map, remove reclaim, exercise ME exclusion,
deny reserved/read-only ranges, and reject crossing/overflow accesses. A small
synthetic layout keeps most tests inexpensive. Intel's 5 GiB example is also
checked with a test-only virtual reservation that commits just the touched
pages. Neither test layout is claimed to be an observed Link configuration.

This view is not yet attached to the original firmware runner or production
WHP mappings. The complete platform permissions and lifecycle contract must
be supplied before that integration. Focused tests pass. The full Windows suite
also passed with exit 0 and its final success marker in
`logs/native-suite-intel-dram-view.log`; the adjacent `.exit` records status,
and the wrapper was confirmed terminal. This validates regressions, not Link
firmware boot or kernel storage discovery.

## ME reservation owner

`intel_me_segment.h` implements D0:F0 MESEG_BASE (70h–77h) and MESEG_MASK
(78h–7Fh) from Intel 326769-004 sections 2.5.19–20, pages 61–62. Page 23
establishes that ME storage is carved out of TOM and is inaccessible to host
processor accesses. The extract is pinned in the static audit.

The registers preserve byte/word/DWORD lanes, mask reserved bits, and model
the documented Uncore reset values. MASK bit 11 enables the reservation;
MASK bit 10 locks both registers, including enable and the lock itself. A
write setting the lock commits that write's fields; later writes are dropped.
Both registers have explicitly documented TXT locking. Reset is an explicit
Uncore event, not an assumed consequence of an arbitrary VM or device reset.

MEMASK defines which address bits must match MEBASE. The decoder accepts the
documented power-of-two MiB reservations and verifies that the effective
matched interval ends at TOM. Base bits not selected by the mask are ignored
for comparison. Noncontiguous masks and placements that do not end at TOM
remain unsupported; they do not expose storage as ordinary RAM. Disabled ME
reservation yields zero excluded bytes. A missing owner rejects access.

This replaces the DRAM view's manually supplied size. Integration tests program
the registers, exercise low/high physical memory and reclaim, and show that
locking the reservation prevents a later disable write from exposing its bytes.
This models reservation state, not execution of ME firmware or its communication
interfaces. The original firmware runner and WHP backend are still not attached.

Focused register and backing-view tests passed. The full Windows suite passed
with exit 0 and the final success marker in `logs/native-suite-intel-me.log`;
the adjacent `.exit` records status and its wrapper was confirmed terminal.
No Link boot, storage discovery or firmware handoff is inferred from this run.

## Original reservation arithmetic and protection scope

`python vmm/tools/audit_link_reserved_memory.py` checks the pinned original
stage's GGC/TSEG instructions and records the comparison with Intel's contract
in `link-reserved-memory-audit.json`. This is static evidence, not executed
register reads or observed Link settings.

The original domain callback reads GGC at 50h, branches on bit 1, computes
GMS as code times 32 MiB, and computes GGMS as code times 1 MiB. Intel's
pages 54–55 distinguish cases that this arithmetic does not validate:

- GMS code 11h means 1 GiB in hardware; the original formula yields 544 MiB.
- GGMS code 3 is reserved, although the original formula yields 3 MiB.
- GGC bit 1 disables IGD VGA decoding, not the whole graphics device.
- BIOS must not combine zero GMS with enabled VGA decoding.

An emulator must preserve the hardware encodings and reject unsupported
reserved behavior. Firmware arithmetic alone is not sufficient evidence of
the hardware contract, nor a reason to select a convenient GGC value.

The original TSEG calculation subtracts the raw TSEGMB readback from UMA base
before rounding down to KiB. An illustrative 8 MiB difference becomes 8191 KiB
if TSEGMB's lock bit is already set. This is ordering sensitivity, not proof
that normal firmware encounters an error.

The audit also checks an eleven-register read/OR/write lock sequence stored
at expanded-stage offset 3A97Ch. It matches the pinned published
`intel_sandybridge_finalize_smm` source: GGC, DPR, ME, REMAPBASE/LIMIT, TOM,
TOUUD, BDSM, BGSM, TSEGMB and TOLUD. ME uses bit 10; the other listed locks use
bit 0. The source revision differs from the original image. The stored-code
location is not asserted to be its runtime SMM entry address. Relocation and
cold-boot dispatch remain unproven; the guarded caller is audited below.

Intel's pages 19–23 also prohibit replacing the DRAM permission callback with
one universal reserved-range filter. CPU TSEG protection depends on SMRR and
SMM/cache attributes; TSEGMB protects against DMA. DPR applies to DMA and
GMADR after VT-d translation. Direct GSM access differs from graphics
translation/fetch access. PAM routes reads and writes independently. These
inputs must be represented before the corresponding accesses are authorized.

Validation: the focused static audit passed. No device behavior changed in
this audit, so the full suite was not rerun. This establishes requirements for
integration, not another guest-boot milestone.

## Finalization command and guard

The same static audit now verifies the original callback stored at expanded
stage offset 3A8C8h. It compares its command argument with CBh and checks a
PIC-relative guard. A nonzero guard skips finalizers; a zero guard reaches four
calls, including the independently matched northbridge lock routine, before
storing 1. The PIC thunk and address arithmetic place the initially zero guard
at stage offset 3E8BCh. These are image-relative observations, not asserted
runtime SMM addresses.

Published Link `mainboard_smi_apmc` corroborates the command and guard. Its
call order is ME, PCH, northbridge, then CPU finalization. The CPU target is
now independently matched below; the ME and PCH identities in this audit
remain ordering correspondence. Published PCH code reads APM_CNT, relocates the mainboard
callback through `tseg_relocate`, and invokes it with the command byte.

Original bytes at stage offset 1404Eh encode `mov al, 0xcb; out 0xb2, al; ret`.
The published `mainboard_suspend_resume` hook contains that operation. This is
resume-path evidence; it does not establish that cold boot takes the same path.
The published files are pinned at revision
4bef46f6aa2be4e5ede97541673685ff6e1c3795, which differs from the original image.

The next cold-boot trace must locate the command issuer in the original boot
chain and establish SMI delivery, SMM relocation/state, finalizer execution and
return. Merely accepting a port B2 write, pre-setting the guard, or host-locking
the register banks would not demonstrate those operations. The guarded static
path also means that a repeated command need not repeat all hardware writes.

Validation: the expanded focused audit passed. No device behavior changed and
the full suite was not rerun for this static evidence update.

## Original payload's pre-kernel trigger

`python vmm/tools/inspect_link_payload.py` extracts and hashes the original
`fallback/payload` at CBFS header offset 73C880h in the pinned Link AP image.
Its banner is `U-Boot 2011.12-g3110373 (Nov 18 2015 - 13:04:37)`. The short
commit resolves to published U-Boot commit
3110373eb3d2482e0d96f7a359cdd1cfc319364e. This matches source identity, not an
independently reproduced build. The payload must not be assumed to be
Depthcharge merely because this is a ChromeOS board.

The CODE segment loads at 01110000h and the declared entry is 01110008h.
Its expanded 265712 bytes have SHA-256
1808552f71958e155c7cc9c03827aca327b7a0dca1926ad45a70f6afa93bf4ab.
The DATA segment and all segment metadata are recorded in
`link-payload-finalization.json`. CODE's declared memory size exceeds its
expanded bytes; this audit does not emulate initialization of that tail.

Original code at 01110310h matches `board_final_cleanup`: it reads MTRRcap,
examines the last variable MTRR, and conditionally clears that base/mask pair
when its type is write-protected, with the surrounding cache-control sequence.
It then prints `Finalizing Coreboot` and, at 01110357h–01110359h, issues
`mov al, 0xcb; out 0xb2, al`.

The original `boot_zimage` path calls cleanup at 011125F1h, before its eventual
indirect kernel jump at 0111261Ah. The matching ChromeOS `boot_kernel` source
prepares boot parameters and calls `boot_zimage`; the original call site at
01120A31h is also checked. This supplies a pre-kernel payload trigger separate
from the previously identified resume hook. Legacy boot can call cleanup too,
so an observed cleanup invocation alone would not prove verified kernel boot.

This establishes the static path. It does not establish successful kernel
selection, signature enforcement, SMI delivery, SMM relocation, finalizer
execution, RSM, or the kernel jump. Those operations must actually execute.
The next integration must also preserve the MTRR/cache work preceding the
APMC write, not reduce cleanup to a port-write acknowledgement.

Validation: extraction, hashes, segment bounds and the focused instruction
audit passed. No device behavior changed; the full suite was not rerun.

## Original CPU finalization dependency

The reserved-memory audit now checks every instruction in the CPU finalizer
at stage offset 376C1h and its helper at 37688h, through the tail jump ending
at 3770Ch. It independently matches the fourth callback target to published
[`intel_model_206ax_finalize_smm`](https://chromium.googlesource.com/chromiumos/third_party/coreboot/+/4bef46f6aa2be4e5ede97541673685ff6e1c3795/src/cpu/intel/model_206ax/finalize.c).
The source and register-name header are pinned in the JSON evidence manifest.
This source revision differs from the original firmware; the binary itself
establishes the sequence:

| MSR | Bit set | Condition |
| --- | --- | --- |
| E2h | 15 | Always on entry |
| 13Ch | 0 | CPUID leaf 1 ECX bit 25 is set |
| 1AAh | 22 | Always after the conditional branch |
| 2E7h | 0 | Final tail call |

The helper performs RDMSR, tests the selected bit, and skips WRMSR if it is
already set. Otherwise it sets that bit, preserves the remaining EDX:EAX
value, restores the original MSR index and writes it. Both its low-half and
high-half branches are audited; these four callers use only low-half bits.
CPUID's EBX result is discarded by restoring the saved PIC register.

The optional power-limit-lock operations in published source are absent from
this original routine. They must not be added to its expected execution trace
just because the source contains them. Conversely, these observed writes do
not establish reset values, writable masks, lock reset domains or physical
side effects. Those need processor documentation before a device model can
service the accesses.

This is static firmware evidence, not an execution result. It narrows the CPU
contract required by the original finalization path; SMM entry, relocation,
execution and RSM remain unproven. The focused audit passed; no virtual device
behavior changed and the full native suite was not rerun.

## GGC register owner

`vmm/include/intel_ggc.h` implements the documented D0:F0 50h–51h register
contract from Intel 326769-004 section 2.5.13 (pages 53–55), independently of
GPU rendering. Uncore reset supplies 0028h. Aligned byte/word accesses retain
unwritten lanes; GGCLCK locks the entire register, including itself. A write
setting the lock commits its other fields before locking. The externally
supplied TXT lock suppresses register changes. No VM reset or S3 lifecycle is
wired to this owner yet.

The defined writable mask is 43FBh. Bit 14 is unusual: the table calls it
reserved but specifies RW-L access. Its readback is retained, while size
decoding refuses to authorize any interpretation when it is set. Other
reserved bits are read-only zero.

`intel_ggc_sizes` decodes raw DSM/GSM sizes. GMS 11h yields 1 GiB; values above
11h and GGMS 3 are rejected without changing either output. It does not copy
the original firmware's narrower arithmetic. This decoder neither validates
the full memory layout nor authorizes access to reserved memory. IVD/DEVEN
constraints, VGA routing, Device 2 class-code behavior and reservation
placement still belong to the platform and remain unwired.

The new regression is built and run by `build-windows.ps1`. It covers every
GMS/GGMS encoding, reset, reserved fields, partial writes, lock-setting writes,
TXT locking and invalid requests. The initial test build failed because the
new owner was absent; the implementation then passed with warnings as errors.
Read-only review found no correctness defects within this scope.

The full native Windows suite completed with exit 0 and its final success
marker in `logs/native-suite-intel-ggc.log`; the adjacent `.exit` records the
process result. This verifies the regression suite, not a complete Link
platform attachment, guest storage discovery, root mount or firmware handoff.

## Cross-register reservation geometry

`vmm/include/intel_reserved_layout.h` composes the GGC size decoder with the
boundary register bank. It checks BDSM = TOLUD - DSM size and BGSM = BDSM -
GSM size, guards subtraction, and requires TSEGMB at or below BGSM with the
documented 8 MiB base alignment. The returned half-open ranges cover DSM,
GSM and TSEG. Register lock bits are excluded from every address calculation;
rejection leaves the entire output unchanged.

This is a layout consistency check, not an address-space router or security
policy. It cannot establish that IGD or extended SMRAM is enabled, that a
particular TSEG size is supported by Link, or that the backing memory exists.
CPU SMRR/SMM/cache rules, DMA protection, DEVEN/IVD consistency and graphics
translation permissions remain separate obligations. Empty ranges describe
geometry only. The checker is not yet attached to the production WHP path.

Evidence is Intel 326769-004 sections 2.3.2.2, 2.5.13 and 2.5.33–36, already
hash-pinned in the memory-map and reserved-memory audits. The boundary-register
prose contains older references to offset 52h; size decoding uses the dedicated
GGC table at 50h–51h, including its 1 GiB encoding, rather than those references
or the old firmware's arithmetic.

The focused regression uses synthetic register states, including 506 MiB
TOLUD with 32 MiB DSM, 2 MiB GSM and 8 MiB TSEG. It checks mismatches, lock
invariance, underflow, reserved encodings, empty ranges and rejection of the
old 17-times-32-MiB interpretation. The initial build failed without the new
header; the implemented checker then passed with warnings as errors.

Read-only review found no correctness defects within this scope. The full
native Windows suite completed with exit 0 and its final success marker in
`logs/native-suite-intel-layout.log` (status in the adjacent `.exit`). Link's
storage and firmware-handoff acceptance gates remain unproven.

## Original finalizer prefix execution

`python vmm/tests/test_link_ggc_finalizer.py` now extracts the hash-pinned
original stage from the Link AP image and runs its northbridge-finalizer
prefix through the existing software CPU. The bounded probe begins at
13A97Ch in a synthetic flat protected-mode context. It supplies no SMM entry,
relocation, ECAM-enable setup or earlier initialization history.

The original `mov ax, [F0000050h]`, `or eax, 1`, and
`mov [F0000050h], ax` instructions access the actual GGC register owner.
Starting from documented Uncore reset, the read returns 0028h and the write
locks the register at 0029h. A second execution starts a fresh CPU context
while retaining that locked owner, reading and writing 0029h. This tests
retained lock state, not a hardware reboot or resume path.

Each run stops at 13A98Bh on the following DWORD read from F000005Ch (DPR).
The probe supplies no value for this unsupported register. Retrying that step
must again fail without changing CPU state, GGC or the count of accepted
GGC accesses. Stage memory is read-only to the probe's bus; writes are routed
only to GGC. The callback does not return and the other locks do not execute.

The wrapper pins the complete extracted stage and exact prefix bytes, checks
the original temporary file remains unchanged, applies a ten-second execution
timeout, and invalidates stale evidence before compiling the probe. It records
the checked compile command and verifies source/executable hashes remain
unchanged across build and execution. Trace, executable/source
hashes and limitations are in `logs/link-ggc-finalizer.log` and `.json`.
The build runs this regression automatically. Its first run failed because
the new probe executable was absent; the implemented probe then passed.

Review identified stale-evidence risks in the initial external-build design.
Moving compilation into the wrapper resolved them; a controlled compiler
failure replaced the prior passed report with failure and never executed the
probe. A subsequent real compile/run passed. Review of the revised wrapper
and exact GGC reset/read/write assertions found no further actionable issues.

This is original-instruction integration evidence for GGC, beyond host-only
register tests. It is not evidence of original firmware execution from reset,
SMM delivery, complete finalization, RSM, Verified Boot or kernel handoff.

Validation: the full native Windows suite completed with exit 0 and its final
success marker in `logs/native-suite-link-ggc-execution.log`. Evidence-wrapper
and assertion hardening occurred after the suite had run this new probe;
the final probe was rebuilt and rerun successfully after suite completion.
The interpreter and GGC model were unchanged throughout.

## DPR evidence conflict

`python vmm/tools/audit_link_dpr.py` pins a conflict relevant to the next
finalizer instruction. The original sequence reads F000005Ch, sets bit 0,
and writes the DWORD back. This establishes software intent, not that the
physical register accepts that bit as a lock.

Intel 326769-004 section 2.5.16, page 57, describes bit 0 as RO reserved,
bits 31:3 as RO reserved, bit 2 as EPM and bit 1 as PRS. Its overall access
summary nevertheless includes RW-KL. Rendering and visually checking the
page confirmed this is not a text-extraction mix-up with the adjacent PAVPC
table. The page does not supply a complete range-size/top/lock contract.

Newer [Sandy/Ivy Bridge coreboot romstage](https://github.com/coreboot/coreboot/blob/5e26df13aa2d58d9ec9d3cd667e9d62c86fc3f37/src/northbridge/intel/sandybridge/romstage.c)
programs DPR lock, EPM and size when TXT is configured. Its
[memory-map code](https://github.com/coreboot/coreboot/blob/5e26df13aa2d58d9ec9d3cd667e9d62c86fc3f37/src/northbridge/intel/sandybridge/memmap.c)
states that the top is a read-only hardware mirror of TSEG base and subtracts
the enabled region from usable memory. The shared TXT union defines lock at
bit 0, PRS at bit 1, EPM at bit 2, size at 11:4 and top at 31:20.
This is chipset-specific corroboration, stronger than copying a newer CPU's
datasheet, but still a different source revision from Google's original image.

The JSON manifest records both sources without silently resolving their
disagreement. Lock/reset applicability, PRS transitions and in-flight DMA
behavior still need to be established before claiming the complete contract.
Any implementation must apply protection to DMA/GMADR after translation,
independently of other checks, rather than excluding all ordinary CPU traffic.
The finalizer probe continues to stop at DPR. Ignoring the lock write or
returning a convenient zero would not establish its intended protection.

Validation: source hashes and original DPR instruction bytes passed the
focused audit. No device behavior changed; the full suite was not rerun for
this evidence update.

The DPR source history now includes two published test reports. The
[memory-map change](https://github.com/coreboot/coreboot/commit/ede87184f8a3f21926ae3458418ec225052e07a3)
records Debian boot logs with TSEG at 80000000h and a 3 MiB DPR beginning at
7FD00000h. The [initialization change](https://github.com/coreboot/coreboot/commit/68ff33720a234d72e1b7152512198165e2cfc8e5)
reports TXT/QubesOS/TBoot operation and recovery from forced shutdown or power
removal on a Dell OptiPlex 9010. These are author-reported tests preserved with
their changes, not reproduced measurements, Link traces or DMA-isolation tests.

[Intel's TXT guide, revision 017.7](https://cdrdv2-public.intel.com/315168/315168_TXT_MLE_DG_rev_017_7.pdf)
adds a necessary interface distinction: its TXT.DPR table describes MMIO
offset 330h with bits 3:1 reserved, whereas the chipset PCI interface has
EPM/PRS fields. Its note about later SGX platforms moving DPR to uncore points
back to platform datasheets; it is not evidence that Link has that later
configuration. The guide and commit records are hash-pinned by the audit.
They improve provenance without resolving the remaining chipset lifecycle
questions. The focused audit passed; the explicit DPR stop remains unchanged.
