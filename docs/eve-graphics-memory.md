# Eve memory discovery against the existing configured owner

The original Eve kernel's memory-consumer contract is compatible with the
six bounded layouts currently represented by cml_igd_memory. This is a
source-level compatibility result, not permission to rename that component
as a complete Kaby Lake platform or infer physical Eve register defaults.

## Original-source execution

Run:

    .venv-tools/Scripts/python.exe tools/trace_eve_graphics_memory.py

The shared stolen-memory probe now accepts a strictly selected Eve source
profile while preserving its default Hatch behavior. It hashes the exact
Eve revision ca5ac6161115 inputs before extracting unchanged functions.
The early-quirks table associates INTEL_KBL_IDS with gen9_early_ops.
The probe invokes those operations directly; it does not execute kernel
PCI enumeration.

Results:

- 512 stolen-size/base fixtures pass: all GMS bytes with zero/nonzero masked
  bases, including low-bit masking and unchanged resource state on early exit.
- Six configured-owner cases pass: 32/64 MiB DSM crossed with 2/4/8 MiB GSM.
  Original functions read the actual existing CML owner's GPU configuration
  interface at word 0x50 and dword 0x5c, then request the expected reservations.
- All 65,536 input words pass the original GGMS decoder: field 0 produces zero;
  fields 1/2/3 produce 2/4/8 MiB. Other bits do not change that decoder.
- Two original gen8_ggtt_invalidate calls generate exactly two writes of 1
  to 0x101008 in a recording shim. This records requests, not hardware completion.

E820 services record requests; no running guest memory map is changed.
All possible decoder inputs are tested as software inputs, not advertised
as valid physical configurations. The owner tests remain limited to its
existing supported layouts. Results and hashes are retained in
[the evidence manifest](eve-graphics-memory-evidence.json).

## Kaby Lake layout evidence

Intel Kaby Lake PRM Volume 5, printed page 6 (zero-based PDF page 19),
specifies a 16 MiB GTTMMADR allocation: 2 MiB MMIO, 6 MiB reserved,
8 MiB GGTT alias. Thus GGTT begins at BAR base + 8 MiB. The same page
requires PTE writes through that alias rather than direct writes to GSM.
This independently supports the existing internal GGTT window's layout.
It does not establish the firmware-programmed GGC value. The pinned Gen8+
driver decodes GGMS from bits 7:6 of the 16-bit config word at `0x50`, while
the BIOS also selects GMS at bits 15:8. The KBL guest model therefore leaves
that read unsupported until the matching Eve value is evidenced.

Source: [Intel-authored Memory Views PRM](https://kiwitree.net/~lina/intel-gfx-docs/prm/kbl/intel-gfx-prm-osrc-kbl-vol05-memory_views.pdf).
The preserved PDF SHA-256 is
8b15ca979b4f356888dd0b4b46482cd05457949974c1dde1abd6914f911fd8e0.
Its printed page 35 also contains legacy smaller-table wording alongside
64-bit PTE descriptions; do not substitute those older sizes for the
Gen9 table and matching source.

[Eve's original intel_ggtt.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/i915/gt/intel_ggtt.c)
maps the table at BAR0 base plus half its length, obtains the aperture from
PCI resource 2, and computes virtual coverage as table bytes / 8 * 4096.
For non-LP Gen9 it uses ioremap_wc. The no-cache branch is for Gen9 LP or
generation 10 and later; generation names alone must not be confused with
Intel marketing generation numbers.

## Unresolved contracts

These results do not establish Kaby Lake's complete PCI BAR write/reset
contract, physical GGC/BDSM/BGSM/TOLUD values, locking, reservation protection
or guest CPU/DMA ordering. No CML register defaults were copied into Eve.

The original invalidation function comments that its uncached MMIO write
flushes prior GGTT write-combining buffers before requesting invalidation.
The pinned Eve `intel_ggtt.c` implementation and public Intel graphics
documentation identify this operation as a write of
`GFX_FLSH_CNTL_GEN6_EN` to MMIO `0x101008` for Gen8+ GGTT invalidation. The
Kaby Lake model accepts that exact four-byte write and records a request, but
intentionally exposes no completion readback, cache-generation state, or reset
result. A source-level write with no polling loop does not prove immediate
completion, arbitrary readback, or permission to drop the write. Likewise,
uncached internal host tests do not demonstrate guest write-combined access
correctness.

Evidence: [Eve's original `intel_ggtt.c`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/i915/gt/intel_ggtt.c)
and [Intel's published GGTT flush description](https://www.x.org/docs/intel/IVB/IHD_OS_Vol1_Part3.pdf#page=191).

Remaining topology/fuse requirements are recorded in
[the identity audit](eve-gpu-identity.md). The original VBT is available,
but no attached Intel GPU, rendering execution or original-driver
initialization has been demonstrated.

## Validation scope and next work

Both original Hatch modes were rerun after sharing the profile selector:
512 fixtures and six configured-owner cases passed. Eve's corresponding
tests and GGMS/flush-request probe passed. Invalid source-profile selection
is rejected. No device source, guest image or firmware binary changed.
No new native full-suite or guest-boot result is claimed; STRAP0 and ASF01
stops remain unchanged.

The next engineering dependency is GGTT invalidation and ordering, alongside
the explicit PCI/firmware integration policy. The data layout and early
discovery functions are now checked against Eve's exact source, so repeating
those compatibility searches is unnecessary without new contradictory evidence.

The [predecessor-register follow-up](gen9-flush-predecessor.md) found a physical
Broadwell description of 0x101008. It does not yet establish Kaby Lake
applicability, so the unsupported runtime behavior is unchanged.
