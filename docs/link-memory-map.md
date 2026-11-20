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

Validation: the focused static audit passed. No device behavior changed and the
full Windows suite was not rerun for this evidence-only change. Original
firmware handoff and Link storage integration remain unproven.
