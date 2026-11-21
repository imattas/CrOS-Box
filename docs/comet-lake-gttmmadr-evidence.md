# Comet Lake graphics BAR evidence

New primary evidence: Intel document **615212-003**, May 2020, supports the
Comet Lake U/H/S processor families. Section 4.10, printed pages 95–96,
defines GTTMMADR:
[Intel datasheet](https://cdrdv2-public.intel.com/615212/615212-003.pdf).

| Property | Documented contract |
| --- | --- |
| PCI location | Device 2, function 0, offset 0x10; 64-bit register |
| Allocation | 16 MiB, non-prefetchable |
| Layout | First 2 MiB MMIO, next 6 MiB reserved, final 8 MiB GGTT |
| Base | Bits 38:24 |
| Reset value | 4 |
| Bits 63:39 | RW reserved; software must keep zero, addressing above 512 GiB unsupported |
| Bits 23:4 | Hardwired zero |
| Low flags | Memory space, 64-bit BAR, non-prefetchable |

The section states that writes to this window invalidate cached translations
through hardware snooping. It requires PTE updates through the alias, rather
than direct writes to physical GSM. This supports synchronous table updates in
the current uncached internal window; it does not establish separate flush
register readback, completion timing or outstanding-request semantics.

The overview on printed page 19 contains older 4 MiB / +2 MiB wording,
inconsistent with section 4.10 and the pinned Hatch driver's 16 MiB / +8 MiB
layout. Use the specific register description corroborated by that driver,
and retain this discrepancy in the evidence rather than silently combining
the two layouts.

## Implementation consequence

The existing `pci_memory_bar` helper already has the necessary representation:
64-bit, 16 MiB size, reset base zero, no prefetch. Its storage preserves the
upper RW bits. A Comet Lake adapter must reject address decoding while any
base bits above bit 38 are set; masking them away would instead alias an
unsupported address into valid memory. An all-ones sizing write is a real
register write, not permission to retain the prior decoded address.

The next runtime task can therefore bind this BAR to `gen9_gtt_window`, with
explicit owner-provided PCI memory-enable and platform-readiness gates. It
must preserve unknown entries, reject the reserved gap and unrelated MMIO,
validate whole accesses, and maintain rejection of 0x101008. This is internal
bus integration; it must not claim a complete enumerated Intel GPU or select
unverified device/revision/subsystem identities.

This evidence removes the BAR-layout dependency from that task. Physical GSM
reservation and complete platform identity remain separate requirements.
No generic graphics flush register description was found by searching this
document for `101008`; the flush sections found describe VT-d structures and
must not be substituted for the graphics register contract.

## Provenance and validation

The local artifact is `downloads/intel-cml-615212-003.pdf`, 2,967,878 bytes,
SHA-256 `0b4936ca7eeed4fbcdfd741cdf4c0a138b70d07041cba73c8c1aab8af633c345`.
This is documentation review, not a new runtime capability. No device code or
guest file changed; the native suite was not rerun. The latest passing suite
remains the GGTT-window run. Original i915 initialization and graphical login
remain unproven.

Subsequent implementation: [the Comet Lake BAR adapter](comet-lake-gtt-bus.md)
now binds the documented configuration fields to the internal GGTT window.
It is not yet attached to the original guest.
