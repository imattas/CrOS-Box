# Flush-register evidence from an older platform

A bounded follow-up to the [GVT audit](gen9-flush-gvt-audit.md) found a
physical-register description in Intel's Broadwell PRM, Volume 12, revision
10.15, printed page 5 (zero-based PDF page 8).

[Intel-authored Broadwell register manual](https://kiwitree.net/~lina/intel-gfx-docs/prm/bdw/intel-gfx-prm-osrc-bdw-vol12-pcie_config_registers_1.pdf)

The entry is MPGFXTRK_CR_GFX_FLSH_CNTL_0_2_0_GTTMMADR, offset 0x101008,
32 bits. It describes bit 0 as write-only, with default zero and an uncore
reset designation. CPU writes invalidate graphics TLBs in the System Agent;
the data is discarded and reads return zero. This is a side-effect register,
not ordinary read/write storage. The table does not enumerate all reserved
bits or sub-dword accesses and does not specify a completion delay.

The description applies to Broadwell. It has not been established as the
complete Kaby Lake contract. The matching Eve driver uses the same offset
and writes 1, but source usage alone does not transfer every older-platform
property to newer silicon. No runtime handler was added.

## Research boundary

The search used the fully qualified register name and System Agent terminology
as well as the Linux symbol. It found older Haswell/Broadwell documentation,
not a matching Kaby Lake register specification. The available Kaby Lake PRM
directory has Display as Volume 12 and a five-page MMIO Volume 13; a text scan
of that MMIO volume found none of the symbol/address variants. That bounded
absence is not proof that no applicable public document exists.

The [manifest](gen9-flush-predecessor-evidence.json) records the document hash,
size, page and limits. Four content checks verified the preserved PDF's
address, width, affected System Agent and read behavior. No full native suite
or original guest test was run for this evidence-only update.

## Implementation consequence

Preserve the explicit unsupported stop. A future evidenced implementation
needs to order prior GGTT publication, perform the affected translation
invalidation and define behavior during outstanding accesses/reset. Merely
adding zero readback would not supply those effects. Conversely, copying
GVT's virtual-register storage would conflict with this older physical
register description and is not a substitute for the missing target contract.

The next evidence needed is a Kaby Lake/System Agent specification or a
published applicability statement connecting this contract to that platform.
Do not repeat searches of the same driver definition or the same GVT handler.
Work on independent integration can continue, but a full original i915 boot
still cannot bypass this operation or the unresolved topology inputs.
