# Comet Lake BAR-to-GGTT integration

`cml_gtt_bus` connects the documented graphics BAR to the existing Gen9 GGTT
window. The register contract comes from Intel 615212-003 section 4.10 and is
recorded with its source hash in
[the Comet Lake evidence note](comet-lake-gttmmadr-evidence.md).

## Implemented behavior

Initialization binds a borrowed window and resets only the adapter's BAR to
the documented value 4: 64-bit, non-prefetchable, 16 MiB, base zero. It does
not reset the table or claim a physical GPU reset sequence.

Aligned byte/word/dword configuration accesses at 0x10..0x17 use the existing
PCI BAR model. Address writes, including all-ones sizing writes, alter actual
stored state. Fixed low flags and size-mask bits retain their documented
values. Upper RW bits remain readable; setting an address above bit 38 makes
memory decoding unsupported rather than aliasing to a low address.

Memory accesses require explicit owner-provided PCI memory-enable and platform
readiness. Valid qwords at BAR+8 MiB reach the table window. Relocation disables
the old address and preserves table contents. Full-span bounds, entry knowledge
and access alignment are checked before any update. The first 2 MiB's unrelated
MMIO, the reserved 6 MiB gap, unsupported widths and unbacked entries all fail.
The flush address remains unsupported. The downstream translation operation
performs actual authorized RAM transfers through entries written via this bus.

## Boundaries

This is an internal adapter, not a complete PCI function. It does not expose
vendor/device/revision/subsystem IDs, model the command register itself, or
create a GPU in the WHP guest's PCI topology. The owner must establish resource
conflicts, physical GSM reservation, power/reset domains, synchronization and
the meaning of the readiness gate. The window lifetime must exceed the bus's.
No generic-device infrastructure receives Comet Lake-specific register policy.

## Tests

`test_cml_gtt_bus.c` exercises reset BAR readback, fixed bits, gated writes and
unknown reads, real table-to-RAM effects, relocation above 4 GiB, old-address
rejection, reserved/MMIO/unbacked offsets, alignment and width errors, all-ones
sizing, upper-bit preservation with rejected decoding, partial configuration
writes, invalid-write atomicity and reinitialization without invented GSM reset.
The regression is wired into `scripts/build-windows.ps1`, and therefore the full native
Windows suite.

The full native Windows suite completed with exit 0 and its final success
marker in `logs/native-suite-cml-gtt-bus.log`; `.exit` contains 0. Both fresh
original ChromeOS installed-system logs reached `localhost login:` at line 422
(`cros-box-installed-tpm.log` and `fresh-20261117-regression-boot.log`). Existing
unsupported AMD GPU/firmware stops remain unchanged. These are preserved
Gumboz guest results; no new guest i915 initialization or graphical login is
inferred. Log hashes are recorded in `comet-lake-gtt-bus-validation.json`.

Next: establish coherent PCI-function configuration and physical GSM/platform
gates before attaching this adapter. GFX flush semantics and the remaining
graphics initialization interfaces still need implementation/evidence.

The [Hatch stolen-memory probe](hatch-stolen-memory-contract.md) now establishes
the original kernel's GPU-side configuration reads and E820 reservation calls,
which must be satisfied by that coherent platform state.
