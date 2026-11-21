# Hatch stolen-memory discovery contract

This records the original kernel's consumer behavior before adding the platform
state behind the Comet Lake GGTT bus. It is original-source execution with host
fixtures, not a guest boot or proof that every fixture is legal hardware state.

## Actual early reads and side effects

At pinned kernel revision `a4b7ca125cbd`, `INTEL_CFL_IDS` includes the four CML
ID groups. `early-quirks.c` associates that macro with `gen9_early_ops`, selecting
`gen9_stolen_size` and `gen3_stolen_base`. This dispatch is source inspection
evidence; the execution probe calls those operations directly.

The reads target the GPU's BDF (0:2:0 in the fixture): word at 0x50 for size,
then dword at 0x5c for base. This differs from the host bridge's register
addresses. The base function masks off the low 20 bits. The size function uses
bits 15:8: below 0xF0 it computes 32 MiB increments; at or above 0xF0 it computes
4 MiB increments starting at 4 MiB. If base or size is zero, discovery leaves
the resource untouched. Otherwise it publishes an inclusive resource end and
requests an E820 reserved range followed by an E820 table update.

Notably, the source comment ends the small-size range at 0xFE but the code also
maps 0xFF to 64 MiB. It does not validate the sum against TOLUD or installed RAM.
These are reasons to retain separate hardware/configuration validation, not to
accept arbitrary decoder output as a supported board state.

`i915_gem_stolen.c` later consumes `intel_graphics_stolen_res`; it also excludes
the first page from Gen8+ stolen allocation and handles a reserved top region.
Early reservation alone therefore does not establish that the entire DSM is
available to rendering or scanout.

## Matching hardware documentation

Intel 615212-003 sections 3.13, 3.34 and 3.35 define host GGC, BDSM and BGSM;
section 4.24 defines GPU BDSM at 0x5c. The specific field tables put GMS in
15:8 and GGMS in 7:6. They require contiguous GSM/DSM geometry. The BGSM prose
contains an older offset/bit reference; its field table instead references
GGC 0x50 bits 7:6. The top-level BGSM default is also inconsistent with its
field table, so no reset constant is inferred here. The GPU chapter skips
offset 0x50 in its register subsections; the original kernel read establishes
the needed guest interface but does not establish its complete write/reset
contract. See [the pinned datasheet provenance](comet-lake-gttmmadr-evidence.md).

Do not reuse Link's `intel_ggc` unchanged: its size fields and encodings belong
to a different generation. Do not populate only host configuration while
leaving the GPU-side reads unsupported or inconsistent.

## Reproduction

Run `.venv-tools/Scripts/python.exe vmm/tools/trace_hatch_stolen.py`. It verifies
the source/header hashes, extracts unchanged original size/base/discovery
functions, and compiles them with Clang. PCI reads enforce the exact BDF,
offset, width and read order. E820 and resource services are explicit host
fixtures. It checks all 256 GMS bytes with zero and nonzero masked bases,
including low-bit masking and unchanged output on early return.

All 512 cases passed twice with identical results. Hash mismatches for both
inputs were rejected. [The manifest](hatch-stolen-source-evidence.json) records
hashes, source URLs and representative outputs. No device implementation or
guest image changed; the native Windows suite was not rerun. Its latest full
passing result remains `logs/native-suite-cml-gtt-bus.log`.

## Next implementation dependency

Create a Comet Lake-specific configured-memory owner with validated GGC sizes,
BDSM/BGSM/TOLUD geometry and consistent host/GPU views. Keep allocation,
protection and GPU readiness separate: coherent register readback does not
reserve RAM, authorize DMA, or initialize a GPU. Resolve reset/lock/write
semantics before advertising those operations. No i915 initialization or
graphical-login milestone is established by this probe.

Subsequent work: [the configured Comet Lake owner](cml-igd-memory.md) implements
the bounded, evidenced size combinations and supplies these reads to the
unchanged discovery functions in a host-source integration test.
