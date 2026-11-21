# Gen9 GGTT modification window

This adds the table-update layer above [Gen9 translation](gen9-gtt.md).
It remains an internal component, not a PCI-attached GPU or a guest-initialized
i915 device. No guest files are changed.

## Implemented behavior

`gen9_gtt_window` owns host-private GSM contents and a separate known-entry
bitmap. It accepts 2, 4 or 8 MiB of backing, corresponding to the nonzero GGMS
sizes decoded by the pinned x86-64 driver. Allocation does not establish a
physical stolen-memory base or a hardware reset pattern. Unknown entries fail
reads and translations explicitly until software supplies them.

Aligned qword reads/writes address BAR0-relative offsets 0x800000..0xFFFFFF.
Writes preserve all 64 bits for readback, including ignored translation bits.
Unbacked entries and other widths/offsets fail without output or table changes.
The implementation does not claim narrower accesses are illegal on physical
hardware; they are outside the implemented, source-tested scope.

Known entries feed the existing protected RAM-transfer path. Changes to a PTE
change subsequent internal translations; an explicitly written non-present PTE
is readable but cannot authorize a transfer. Transfers spanning an unknown
second page leave the first page unchanged. Allocation replacement returns to
unknown state; this is object lifecycle, not a claimed hardware reset sequence.

The table is private backing for the emulator, not an alias mapped into ordinary
guest RAM. PCI decode, GGC/GGMS/BGSM configuration, physical GSM reservation,
aperture gates, engine activity and reset domains remain the owning platform's
responsibility. The API requires serialization and established cache/TLB ordering.

## Original-driver evidence

The unchanged Hatch `intel_ggtt.c` at kernel revision `a4b7ca125cbd` establishes:

- `gen6_gttmmadr_size`: 16 MiB combined BAR for graphics version 8 and later;
  `gen6_gttadr_offset`: GGTT begins halfway through it.
- `gen8_get_total_gtt_size`: nonzero GGMS selects 2/4/8 MiB in this x86-64 path.
- `gen8_set_pte`: `writeq` of a complete entry.
- `gen8_ggtt_insert_page`: page-indexed PTE write followed by the selected
  invalidation callback.
- `gen8_ggtt_invalidate`: writes `GFX_FLSH_CNTL_EN` to `GFX_FLSH_CNTL_GEN6`.
  Its comment requires the uncached MMIO write to order preceding WC writes.

The matching `intel_gt_regs.h` defines that request as bit 0 at 0x101008.
Intel's Kaby Lake PRM Volume 5, printed page 6 (PDF page 20), independently
describes the 16 MiB combined region and upper 8 MiB table window. Its page 75
describes the entries. Source URLs and hashes are in
[the evidence manifest](gen9-gtt-window-evidence.json).

`test_gen9_original_insert.py` compiles the four unchanged functions above
(encoder, qword setter, insert-page and invalidation) with explicitly substituted
host services and containing types. Original qword writes update this component;
the harness verifies readback and real RAM writes at the first two virtual pages
and the last page of the 4 GiB range. The flush service **records requests only**.
A dropped-write negative control fails. This proves a source-level call sequence
and component interaction, not original guest execution or physical invalidation.

## Invalidation boundary

The 0x101008 access is explicitly rejected by the window handler. No register
value, self-clearing bit, flush completion or hardware interrupt is fabricated.
This component has no translation cache, but that alone does not implement the
ordering and outstanding-access requirements of the complete GPU. A controller
must establish that contract before exposing window/aperture operations to the
original guest. The separate GuC invalidation path also remains unimplemented.

## Validation

Focused C tests cover all backing sizes, unknown and invalid entries, real
cross-page writes, remapping, bounds/width/alignment failures, denied transfers
and allocation lifecycle. The original-source harness and its dropped-write
negative control passed. Both are included in the native Windows suite.

The full native Windows suite completed with process exit 0 and its final
success marker in `logs/native-suite-gen9-gtt-window.log`; the `.exit` file
contains 0. Both fresh original ChromeOS installed-system logs reached
`localhost login:` (`cros-box-installed-tpm.log` and
`fresh-20261117-regression-boot.log`). These remain Gumboz baseline results;
no Intel GPU is attached. Existing unsupported AMD GPU/firmware stops remain
unchanged. Log hashes are recorded in the evidence manifest.

The next engineering dependency is matching evidence for GFX flush ordering
and register semantics, followed by coherent PCI/GSM binding.

The subsequent [pinned GVT audit](gen9-flush-gvt-audit.md) separates default
guest-register storage from shadow-table updates and physical host invalidation.
It does not establish standalone flush readback or reset semantics.

New [Comet Lake datasheet evidence](comet-lake-gttmmadr-evidence.md) directly
confirms the table window, BAR fields and write-snooping behavior for the
candidate processor family. BAR-to-window integration can proceed separately
from the still-unsupported flush register.
