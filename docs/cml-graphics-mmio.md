# Unified internal Intel graphics BAR0

`cml_graphics_mmio` connects the existing Comet Lake BAR decoder, Gen9 GGTT
window, fence bank, and forcewake handshake behind one host-side memory-access
entry point. PCI BAR relocation and memory-enable checks therefore apply to
all three register blocks. This remains an internal adapter: no Intel PCI
function is enumerated and no original guest exercises this path yet.

## Contract and evidence

The 16 MiB BAR and its address-width restrictions are described in
[the BAR evidence](comet-lake-gttmmadr-evidence.md). The adapter uses the existing
configuration implementation, including real sizing writes and preservation
of upper RW address bits. An address with base bits above bit 38 cannot decode.
No new PCI device, revision, subsystem, fuse, or ROM values are introduced.

The original Hatch `a4b7ca125cbd`
[uncore source](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/intel_uncore.c)
distinguishes ordinary MMIO from raw wake-handshake accesses:

- `fw_set` / `fw_clear` / `fw_ack` use raw MMIO. The adapter allows supported
  handshake accesses without requiring the domain already to be awake.
- Its Gen9 wake-domain table ends at `0x3ffff`. Fence registers at `0x100000`
  and the GGTT alias at `0x800000` are outside that map. This adapter does not
  introduce an artificial forcewake requirement for them.
- `gen8_shadowed_regs`, selected for Gen9, exempts certain **writes** from
  forcewake acquisition. Reads still acquire the applicable domain. This is
  not permission to accept those registers without implementing their effects.

The adapter supports only the existing aligned DWORD fence/wake operations,
the documented Gen9 GGTT-flush request, and aligned QWORD GGTT operations. The reserved gap,
shadowed ring-tail and power-request registers, and all other MMIO remain
unsupported. Failed reads preserve output; failed writes preserve device
state. DWORD writes with nonzero upper input bits are rejected rather than
silently truncated. Read results are zero-extended to the host's 64-bit result.

## Ownership and state

Construction selects a quiescent host configuration with empty fences and
clear wake requests/readiness, plus caller-provided GT scratch bits. It does
not implement physical reset semantics. The GGTT window is borrowed and its
known/unknown PTE state is preserved. The window must outlive the adapter.
Constructing a replacement owner is not a supported way to reset a live GPU.

The platform owner supplies PCI memory-enable and platform-readiness inputs,
ensures GSM reservation and ordering, and serializes calls. These gates are
distinct from domain readiness. The domain owner still reports actual wake
readiness through `gen9_forcewake_ready`; this adapter never fabricates it.
Fence writes require owner-confirmed quiescence. A DWORD write of `1` to
`0x101008` records one `GFX_FLSH_CNTL_GEN6` invalidation request. The pinned
i915 path does not poll a completion register, so the model exposes no fake
acknowledgement or completion bit. Other values and reads are rejected.
Guest power/reset commands
are not supplied by this change. TXT, asynchronous work and cache behavior
remain outside the supported contract.

Host buffers must not overlap the adapter or its opaque GGTT storage. A new
`gen9_gtt_window_disjoint` query allows the adapter to enforce that rule even
for non-GGTT register accesses, without exposing the window's private layout.

## Validation

`test_cml_graphics_mmio.c` exercises requests and delayed acknowledgements,
GT scratch preservation, fence writes/readback, initially unknown PTEs,
PTE publication followed by actual RAM writes, PCI enable/readiness gates,
fence quiescence, GGTT flush request validation, BAR relocation above 4 GiB, unsupported address bits,
unknown and reserved registers, width/alignment failures, host aliases,
null arguments, and preservation of borrowed PTEs across host construction.
The test initially failed at the unimplemented constructor and then passed.
It is included in the native build and complete Windows regression suite.

The complete native Windows suite passed with process status 0, exit-file
value 0, and the final success marker in
`logs/native-suite-gen9-flush.log`. Both preserved original Gumboz
installed-system boots reached TPM readiness and serial login. The suite
retained STRAP0 and ASF01 stop tests. Three temporary mutation controls were
rejected: bypassing PCI memory enable, bypassing fence quiescence, and
fabricating successful zero-valued reads for unknown MMIO.

These are host-component and baseline-preservation results. This component does not demonstrate i915
initialization, DRM devices, display scanout, rendering, or graphical login.
The next runtime dependency is coherent PCI/platform attachment and actual
domain ownership; undocumented hardware behavior remains an explicit stop.
