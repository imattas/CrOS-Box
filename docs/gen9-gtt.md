# Gen9 client GGTT translation

## Scope and design

The i915 effort needs the newer GGTT format independently of the unresolved
Helios SPI controller. Link's Ivy Bridge decoder cannot be reused: it consumes
32-bit PTEs with a different address packing and attribute layout. This change
adds a separate Gen9 client translation component, without replacing Link or
attaching a speculative Intel PCI identity to Gumboz.

`gen9_gtt_decode` implements Intel's documented client GGTT PTE. A present
64-bit entry maps a 4 KiB page using physical address bits 38:12. Bits 63:39
and 11:1 are ignored. They are not PPGTT permissions, cache attributes or
Gen12 local-memory selection. Absent entries return failure without inventing
a read value or guest fault response.

`gen9_gtt_transfer` consumes a frozen host-endian snapshot with at most
1,048,576 entries. It performs actual linear RAM reads/writes of 1..4096 bytes,
including two noncontiguous physical pages. It validates every span and a
mandatory caller authorization callback before copying. Out-of-range memory,
invalid mappings, denied DMA access and unsafe host-buffer aliases leave RAM
and output unchanged. This preflight guarantee belongs to the host component;
it does not assert hardware transaction atomicity.

The caller must serialize memory and table updates, approve protected/stolen
memory access, establish engine/aperture gates and handle cache/TLB ordering.
There is no cache of translations or persistent state here, so no reset
transition is added. MMIO updates, physical GSM storage, invalidation,
fences/tiling, PPGTT, interrupts and PCI/firmware configuration remain separate
implementation work. The component is compiled into its regression executable,
not attached to a guest device.

## Evidence and applicability

Intel's *Kaby Lake Programmer's Reference Manual*, Volume 5, January 2017,
revision 1.0, printed page 75 (PDF page 89), documents the client HAW=39 layout
and 64-bit entries covering 4 GiB of graphics virtual addresses:
[Intel-authored PRM mirror](https://kiwitree.net/~lina/intel-gfx-docs/prm/kbl/intel-gfx-prm-osrc-kbl-vol05-memory_views.pdf).
The server HAW=46 layout is outside this component's scope.

Hatch kernel revision `a4b7ca125cbd` corroborates the software format:

- `intel_ggtt.c`: `gen8_ggtt_pte_encode` produces address plus present for
  system-memory entries, `gen8_set_pte` writes a qword, and `gen8_gmch_probe`
  selects this encoder. The shared function's Gen12 local-memory branch is
  deliberately not interpreted as Gen9 behavior.
- `intel_gtt.h`: original present and local-memory flag definitions.
- `i915_pci.c`: CML platform declarations use `GEN9_FEATURES`.

This establishes a documented Gen9 client component and agreement with the
candidate's original encoder. It does not prove Helios's physical GPU revision,
BAR/reset values, stolen-memory configuration or complete graphics profile.
Those must be established before binding this component to the guest platform.
Hashes and exact source URLs are in [the manifest](gen9-gtt-evidence.json).

## Tests and acceptance

`test_gen9_gtt.c` covers every individual PTE bit, both directions across
noncontiguous pages, second-page invalid/out-of-RAM/policy-denied failures,
ignored-bit accesses, host alias and alignment rejection, null/length/count
guards, and the final byte of the complete 4 GiB virtual range.

`test_gen9_original_pte.py` hash-checks the original source/header and compiles
the unchanged encoder with host containing types. Its 108 address/cache-level
cases agree with the decoder, and a corrupted-address negative control fails.
This is original-source execution, not original guest machine-code execution.
Both tests are wired into the native Windows regression path.

The full native Windows suite completed with process exit 0 and the final
success marker in `logs/native-suite-gen9-gtt.log` (`.exit` contains 0).
The new component and original-source tests passed in that run. Both original
installed ChromeOS paths reached `localhost login:` in freshly generated
`logs/cros-box-installed-tpm.log` and
`logs/fresh-20261117-regression-boot.log`. Existing explicit-stop tests remain
enabled. No new original i915 initialization, DRM node or graphical login is
claimed: those guest boots exercise the preserved Gumboz baseline.

Next milestone: derive and implement the matching GGTT modification window,
physical table backing and invalidation contract, then integrate coherent
PCI/stolen-memory configuration. The independent Helios SSP/Cr50 work retains
its explicit evidence gaps; Gumboz STRAP0 and ASF01 stops remain unchanged.

Subsequent work: [the GGTT modification window](gen9-gtt-window.md) now provides
known-entry backing and source-tested qword updates. Its flush and PCI binding
boundaries remain explicit.
