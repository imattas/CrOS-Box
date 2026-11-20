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
