# Gen9 X/Y tiled CPU aperture

GMADR now translates fenced X/Y addresses before GGTT translation and performs
real scatter/gather transfers in guest RAM. Unfenced requests retain the
contiguous fast path. No original guest GPU is attached yet.

## Evidence

Intel KBL Memory Views, printed pages 9–13 and 17–18, specifies X tiles of
512 bytes by 8 rows and Y tiles of 128 bytes by 32 rows. Each tile is 4 KiB;
Y uses 16-byte columns, while X uses rows. Fence-relative byte offsets become
surface coordinates, then tile numbers and offsets before GTT translation.

The printed pseudocode's intermediate X expression combines a tile index and
byte offset without an explicit tile-width multiplier. This implementation
uses byte coordinates, corroborated by the tile layouts and the independent
`tiled_offset` implementation in Hatch `gem/selftests/i915_gem_mman.c` at
`a4b7ca125cbd`. That unchanged function is compiled as a test oracle, using its
own division/remainder algorithm.

The same kernel's `detect_bit_6_swizzle` selects NONE for Gen8 and later; the
PRM states that historical GPU address swizzling is no longer used. This model
is Gen9 without legacy bit-6 swizzling, not a default for older GPUs. Source
hashes and document references are in `gen9-tiling-evidence.json`.

## Behavior and limits

`gen9_fences_translate` resolves one byte using actual fence state. No match
leaves it linear. Multiple matches, malformed state, addresses outside 4 GiB
and translated offsets escaping an incomplete tile row fail explicitly. The
last restriction is a supported-scope limit, not a physical fault claim.

GMADR computes all logical byte addresses for a request of at most 4096 bytes.
`gen9_gtt_window_scatter` validates every known/present PTE, RAM boundary and
mandatory physical-access policy check before any copy. Failure on a later
page leaves RAM and read output unchanged. Forbidden aliases among host
buffers, address arrays, fence state, GGTT state and guest RAM are rejected.
The owner still serializes operations and establishes platform readiness,
cache/TLB ordering and resource isolation.

This is synchronous correctness behavior, not cache timing, arbitrary engine
transactions, W/Yf/Ys tiling, rendering or scanout. Translation does not reset
the fence bank or GGTT. PCI attachment and full lifecycle remain separate.

## Validation

The source oracle passes 1,087,578 comparisons across X/Y pitches, non-power-
of-two widths, nonzero bases and the top of 4 GiB. A one-bit corruption is
detected. Focused tests cover known coordinates, actual Y-aperture transfers
crossing noncontiguous physical pages, readback, late-page policy rejection,
invalid-PTE failure atomicity, bounds and aliases. Scatter tests exercise
2/4/8 MiB GGTT configurations and unknown entries.

The oracle is part of `scripts/test-windows.ps1`. The complete native Windows suite
passed on 2026-11-20 with process exit 0 (`logs/native-suite-gen9-tiling.log`).
Both Gumboz installed-system paths and the reserved-memory boot reached login
with TPM ready; STRAP0/ASF01 stops remain passing. Log hashes are recorded in
the evidence JSON. No original-guest i915 initialization, DRM device or
graphical login is claimed; the guest tests preserve the existing baseline.

Next assemble the memory layout, BARs, fences and GGTT into a coherent PCI
attachment. GPU identity, chipset initialization, power/interrupts, display
and rendering remain separate requirements.
