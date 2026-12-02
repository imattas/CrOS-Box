# Grunt/Stoney NBIO v6.1 capability

CrOS-Box now models the independently documented portion of the Stoney NBIO
register window.  The register offsets and writable masks are taken from the
ChromiumOS kernel's generated `nbio_6_1_offset.h` and `nbio_6_1_sh_mask.h` at
commit `673c07c063fb4fc7d50078ba337e5acd7efca18c`.

Implemented state transitions:

* `RCC_PF_0_0_RCC_CONFIG_MEMSIZE` reports the configured backing size and is
  read-only.
* `BIF_FB_EN` preserves the independent framebuffer read/write enable bits.
* `INTERRUPT_CNTL` applies the generated writable-field mask, and
  `INTERRUPT_CNTL2` stores the IH dummy-read address.
* `BIF_SDMA0_DOORBELL_RANGE`, `BIF_SDMA1_DOORBELL_RANGE`, and
  `BIF_IH_DOORBELL_RANGE` preserve only their documented offset and size
  fields.

Accesses must be aligned 32-bit MMIO operations. Unknown offsets, invalid
widths, and writes to read-only state fail without changing state.

`RCC_DEV0_EPF0_STRAP0` remains an explicit stop. Its field layout is public,
but the raw board value is still hardware evidence rather than a safe default.
This model therefore does not claim Stoney AMDGPU initialization or DRM
availability. The focused regression test covers masking, read-only behavior,
alignment, state persistence, and the preserved strap stop.

The Stoney PCI profile now routes enabled BAR2 accesses to this NBIO model.
BAR0 and BAR5 remain range-valid PCI resources but return an explicit failure
until their engine/display contracts are separately established.

Sources:

* [ChromiumOS `nbio_6_1.c`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/amdgpu/nbio_v6_1.c)
* [Generated offsets](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/include/asic_reg/nbio/nbio_6_1_offset.h)
* [Generated masks](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/673c07c063fb4fc7d50078ba337e5acd7efca18c/drivers/gpu/drm/amd/include/asic_reg/nbio/nbio_6_1_sh_mask.h)
