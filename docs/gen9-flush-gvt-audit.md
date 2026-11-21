# GGTT flush: what the pinned GVT implementation establishes

This audit examines Intel's mediated graphics virtualization implementation in
the same source revision as the original Hatch kernel (`a4b7ca125cbd`). It is
architectural evidence, not a physical register trace, a new emulator feature,
or proof that GVT runs in the original ChromeOS image.

## Two different paths

The guest-facing path in `gvt/handlers.c` registers `GFX_FLSH_CNTL_GEN6` using
`MMIO_DH(..., D_ALL, NULL, NULL)`. That macro describes a four-byte register.
`handle_mmio` initially installs default read/write handlers; `setup_mmio_info`
replaces them only for non-NULL callbacks. The NULL registration therefore
retains those defaults when `intel_vgpu_mmio_reg_rw` dispatches the access.
The default handlers use virtual-register
storage. They do not themselves invalidate a physical GPU translation.

The actual mapping path is separate. In `gvt/gtt.c`, a completed GGTT update
translates guest memory into a host DMA mapping, updates the shadow entry and
then calls `ggtt_invalidate(gvt->gt)`. That function brackets an actual
`intel_uncore_write` of the flush request with hardware-access helpers.
Thus default virtual register storage is not the whole implementation of the
hardware operation. Real mapping publication and a real host-GPU request occur
elsewhere.

Split four-byte writes receive additional treatment: GVT records partial PTE
updates and combines complementary halves before completing the shadow mapping.
It also has scratch-page and ballooning behavior. These are mediated-platform
policies, not sufficient evidence to reproduce the exact physical GGTT's
partial-write, invalid-address or failure behavior. CrOS-Box's documented
qword-only window must not silently adopt them as physical semantics.

## Initial state also has an external source

`intel_vgpu_reset_mmio` in `gvt/mmio.c` copies the firmware MMIO image into
virtual registers on the full-reset path, with additional adjustments.
`gvt/firmware.c` implements loading and verification of the saved hardware-state
image, including copying its configuration and MMIO regions. Consequently,
reading a default value out of GVT's virtual array is not evidence that a
standalone GPU's register resets to zero or to an arbitrary constant.

## Consequence for CrOS-Box

Do not implement a generic store-and-return register at 0x101008 merely because
the GVT guest-facing entry uses default handlers. CrOS-Box lacks GVT's complete
shadow-mapping, physical-GPU invalidation and saved-state infrastructure.
Likewise, do not interpret an Intel-authored virtual register implementation as
a complete description of physical register readback, reserved bits or reset.

The existing GGTT window synchronously updates its internal backing and has no
translation cache. This is useful infrastructure, but it does not establish
which hardware clients the flush affects, what outstanding accesses must drain,
or how readback and completion behave. A source-level recording fixture for the
request remains appropriate; claiming hardware completion from it does not.

Next research should target the matching processor/system-agent register
description for 0x101008 and its relation to CPU aperture versus GPU/GuC
translation. The pinned `intel_ggtt.c` already supplies the guest's requested
write and ordering intent; another copy of that definition would not resolve
the missing contract. Before implementing the flush handler, establish:

1. Defined write/read fields, reset and reserved-bit behavior for the target.
2. The affected translation structures and required access ordering.
3. Any completion/acknowledgement semantics and interaction with reset.

The explicit unsupported access remains intact. Independent PCI/GSM work can
continue when its own platform configuration is evidenced. This audit does not
mark the entire i915 project blocked.

## Reproduction and validation scope

[The manifest](gen9-flush-gvt-evidence.json) records exact source URLs, SHA-256
values and the functions inspected. Download the `?format=TEXT` representations
from Chromium Gitiles, base64-decode them and verify those hashes before tracing
the paths above. The saved files are under `downloads/hatch-gvt-*`; they are not
committed guest components.

This change contains documentation and source provenance only. No runtime model
or tests changed and no new guest run was performed. The latest full regression
result remains `logs/native-suite-gen9-gtt-window.log` from the GGTT-window
implementation. No guest i915 initialization, DRM device or graphical-login
claim follows from this audit.
