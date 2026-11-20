# Original-driver IH contract: established fields and remaining lifecycle work

Source revision: ChromiumOS kernel `f1167629f209`. This is an implementation
contract inventory, not an executable Gumboz profile or a claim of working IRQs.

## Applicable driver path

`amdgpu_discovery.c` selects OSSSYS 4.1.0 or 4.1.1 for the Raven family;
both select `vega10_ih_ip_block`. Thus the shared decoder and ring programming
below can be investigated without resolving which raw STRAP0 value Gumboz
returns. This does not authorize inventing that value or choosing a complete
hardware profile.

Pinned sources:

- [vega10_ih.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/vega10_ih.c),
  SHA-256 `34eadbf18b022e5775225223bbbb085b1b5c1ba35948d5515dd77385db012ec1`.
- [amdgpu_ih.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_ih.c),
  SHA-256 `3a68d06ccbc7447f86b2aac4b24c90aa5d1fa509f4f033abd77eae73a03205b3`.
- [amdgpu_discovery.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/amdgpu_discovery.c),
  `CHIP_RAVEN` and `amdgpu_discovery_set_ih_ip_blocks`.

## Vector consumed by the original decoder

`amdgpu_ih_decode_iv_helper` reads eight little-endian dwords and advances RPTR
by 32 **bytes**. These are consumer-visible fields, not proof of reserved-bit
values or hardware timestamp generation:

| Dword | Decoded fields |
| --- | --- |
| 0 | client ID bits 7:0; source ID 15:8; ring ID 23:16; VMID 27:24; VMID source bit 31 |
| 1 | timestamp bits 31:0 |
| 2 | timestamp bits 47:32 in bits 15:0; timestamp source bit 31 |
| 3 | PASID bits 15:0; node ID bits 23:16 |
| 4–7 | four source-data dwords |

The SDMA trap consumer separately resolves the client ID to an engine and the
ring ID to its queue before processing the fence. Filling an arbitrary vector
with zero metadata is not a substitute for deriving the applicable SDMA event.

## Ring programming observed in the original source

`vega10_ih_enable_ring` programs the base in units of 256 bytes, with an additional
eight high address bits. It encodes size as log2(size in dwords). It configures
VMID zero, snooping, writable memory and a selected memory space (bus-address
mode 1 or GPU-address mode 4). The two address spaces must not be conflated.

Ring zero has a separately programmed 48-bit write-pointer writeback address.
The driver initially writes RPTR and WPTR to zero. It independently programs
doorbell offset/enable and ring enable; ring zero additionally has interrupt
enable and an MSI-dependent RPTR_REARM setting. Disabling the ring is followed
by explicit pointer-zero writes: this sequence does not establish that disable
alone resets pointers.

The consumer normally obtains ring-zero WPTR from memory. On an overflow flag,
it rereads the register, moves its software RPTR to `(WPTR + 32) & ptr_mask`, and
pulses OVERFLOW_CLEAR. That establishes a recovery sequence, not a complete
producer model at full occupancy. RPTR updates use either the register or a
doorbell plus a host-memory shadow. A separate SR-IOV rearm helper retries lost
doorbell writes; it must not be generalized into unconditional bare-metal IRQ
delivery.

## Implementation gates

1. Verify vector encoding against the pinned original decoder, with caller-
   supplied event metadata and timestamp provenance. Do not create a synthetic
   timestamp clock and claim hardware equivalence.
2. Establish producer publication order and applicable memory routing. Verify
   DMA bounds and that vector bytes become visible before a published WPTR.
3. Establish pending interrupt/rearm behavior, including events arriving while
   masked, RPTR advancement, ring disable, reset and full-ring behavior. A field
   mask or driver write sequence alone does not define all those transitions.
4. Connect SDMA TRAP only to an implemented event-delivery path. Until then the
   existing explicit unsupported stop remains correct. A callback returning
   success without a vector and applicable interrupt behavior is insufficient.
5. Test the connected model with original consumer code, then the actual guest
   once coherent GPU-profile evidence permits initialization past STRAP0.

This investigation narrows the next work to ring production and interrupt
lifecycle rather than an unknown vector format. No runtime behavior changed;
no fresh guest progress, GPU interrupt, DRM node or graphical login was observed.

Subsequent implementation: [IH transport](ih-transport.md) now supplies ordered
bus-DMA publication and real WHP interrupt delivery through an explicitly bound
SDMA TRAP backend. It leaves the controller lifecycle questions above open;
its synthetic guest test is not original AMDGPU integration.

## Published SDMA defaults versus the diagnostic queue

Further inspection located the matching kernel's
[`sdma0_4_1_default.h`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/include/asic_reg/sdma0/sdma0_4_1_default.h),
SHA-256 `f43a6afd6d3ae92ade71dfb85c9aa188de2ad93cf75c1e4030fb9a818c245b7f`.
The original `sdma_v4_0.c` includes this default header alongside the 4.2
offset/mask headers. It publishes:

| Register | Published default | Relevant interpretation |
| --- | --- | --- |
| SDMA0_CNTL | `0x00000002` | TRAP_ENABLE clear; UTC_L1_ENABLE set |
| SDMA0_F32_CNTL | `0x00000001` | Matches the halted diagnostic starting state |
| SDMA0_GFX_RB_CNTL | `0x00040000` | Ring disabled; RPTR_WRITEBACK_TIMER field equals 4 |

These are source-defined defaults, not a readout of firmware-initialized Gumboz
hardware. The diagnostic `amd_sdma_queue_init` sets its control word to zero
and accepts only its documented implemented fields. Its documentation already
disclaims physical reset equivalence. Replacing that value with `0x00040000`
without implementing the timer would expose behavior the model does not have.
Similarly, returning SDMA0_CNTL=2 without accounting for its cache-control field
would not establish a faithful controller. The default header narrows initial
value research; it does not by itself define every reset, cache or timer effect.

The matching original IH driver programs these separate `IH_RB_CNTL` masks:
RB_ENABLE `0x1`, RB_GPU_TS_ENABLE `0x80`, WPTR_OVERFLOW_ENABLE `0x10000`,
ENABLE_INTR `0x20000`, RPTR_REARM `0x200000`, OVERFLOW_CLEAR `0x80000000`.
Source: `osssys_4_0_sh_mask.h` at the same kernel revision, SHA-256
`9f996a052720a34d5d4d8e06cdc17c72190ed6443c159bbae78fd3879d964c6e`.
Those field definitions establish where control state is encoded, not the
pending-event transitions previously listed. No applicable IH default header
was established by this inspection; the attempted `osssys_4_0_default.h` path
does not exist at the pinned revision.

No runtime state or guest behavior changed in this inspection. The next binding
must distinguish explicit diagnostic configuration from physical reset and
firmware handoff state, and implement the effects of every accepted control
field. Unsupported timer/cache/rearm behavior must remain explicit.

Subsequent work implements a [restricted serialized controller](ih-controller.md)
for enabled publication followed by full consumer acknowledgement and rearm.
It does not resolve masked retention, pending arrivals, overflow or reset.
