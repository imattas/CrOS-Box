# SDMA TRAP to IH publication and WHP delivery

This implements a bus-address publication transport and an optional SDMA TRAP
backend. It does not implement a complete Raven IH register controller or
attach interrupts to the diagnostic Gumboz GPU. The latter still stops at
STRAP0. Unknown controller transitions are still unsupported.

## Evidence and scope

The pinned kernel `f1167629f209` supplies the TRAP packet layout (opcode 6,
28-bit context), the original fence emitter, the eight-dword IH consumer format,
byte pointers, ring-size encoding and writeback addressing. See
[IH contract](ih-interrupt-contract.md) for exact sources and hashes.

AMD's published
[interrupt_handler.cc](https://github.com/gem5/gem5/blob/795b456636e6cc2f13a858a87e9928ae90ec27b9/src/dev/amdgpu/interrupt_handler.cc)
provides bus-address publication ordering: vector DMA completes, then WPTR
writeback completes, then interrupt posting occurs. The new code uses that
ordering, not the reference's placeholder timestamp/PASID or incomplete
control-register behavior.

`amd_ih_transport` takes explicitly supplied ring state, a synchronous physical
system-DMA backend, an actual interrupt-delivery backend and a 32-byte event
whose metadata the caller must establish. It neither chooses metadata nor
claims that arbitrary supplied bytes describe a physical Gumboz event. There
is no timestamp clock, PASID allocation or guessed PCI/MSI capability here.
Bus addresses must not be passed to the GPU virtual-address translator.

`amd_ih_event_encode` now accepts explicit client/source/ring IDs, VMID and its
source bit, a 48-bit timestamp and source bit, PASID, node ID and four source
data dwords. It checks field widths before writing eight little-endian words.
Unused encoding bits are zero; this is a wire-format choice accepted by the
consumer, not evidence of a physical GPU's reserved-bit output or reset state.
The API does not select event metadata for the caller. Invalid input preserves
the output buffer. All input words are captured before output is written.

`amd_ih_sdma41_gfx_route` supplies the established route for SDMA 4.1.x instance
zero's GFX root queue: client `0x08`, source `224`, ring `0`. It requires VMID
zero and a 28-bit TRAP context, places the context in source-data dword one,
and preserves the caller's remaining metadata. Invalid input leaves the event
unchanged. This function is explicitly scoped; it does not infer the physical
GPU revision, enable an interrupt, or supply a timestamp/PASID. Its use in the
WHP test replaces individually entered route constants.

The pinned kernel `soc15_ih_clientid.h` defines SDMA0 as client `0x08` and
`irqsrcs_sdma0_4_0.h` defines SDMA_TRAP as source `224`. The latter is the header
included by the original `sdma_v4_0.c`. Its `sdma_v4_0_sw_init` registers that
source against the SDMA client. `sdma_v4_0_process_trap_irq` selects the graphics
ring for ring ID zero, including both 4.1.0 and 4.1.1. AMD's published
[IH cookie layout](https://github.com/gem5/gem5/blob/795b456636e6cc2f13a858a87e9928ae90ec27b9/src/dev/amdgpu/interrupt_handler.hh)
and its `prepareInterruptCookie` establish the TRAP-context source-data position.
No placeholder timestamp/PASID from that model is adopted.

The owner must serialize accesses and keep the transport, event and backing
storage lifetimes valid. CPU reads and DMA use the same backing in the WHP test.
Each operation checks power-of-two ring capacity, 256-byte base alignment,
32-byte pointer alignment, 48-bit address bounds, and disjoint four-byte
writeback storage. These are supported-input restrictions, not a claim about
every physical GPU configuration. Initialization performs no implicit DMA and
does not model physical reset.

Publication performs a real 32-byte vector write, writes the next little-endian
WPTR, updates the transport's published pointer, and invokes delivery. DMA or
delivery failure latches a host stop and suppresses later commands. Earlier
successful writes remain visible; no rollback or successful completion is
fabricated. Delivery failure after writeback leaves the published pointer in
place, with the transport stopped rather than silently retrying an IRQ.

The next pointer wraps at the ring boundary. A publication that would make the
producer catch the consumer stops explicitly before DMA: physical full-ring
overwrite/overflow semantics remain unimplemented. Consumer updates must be
aligned and cannot consume beyond the published entries. This validates
progress only; it is **not** IH interrupt acknowledgement, RPTR_REARM, or APIC
EOI. Likewise, authorization=false rejects before DMA; it is **not** a model of
what the GPU does with a masked event. Those distinctions are part of the API.

SDMA's optional root-stream TRAP callback must publish/deliver a real event or
reject. A missing backend, unsupported packet bits or unknown event metadata
does not return success. Backend rejection stops SDMA before subsequent fences.
Indirect buffers do not inherit this callback. The existing diagnostic GPU
does not bind one, preserving its unsupported path.

## Validation

`test_amd_ih_transport.c` exercises actual backing-memory writes, preserved
event bytes, little-endian pointer publication, ring-end wrapping, consumer
bounds, disabled authorization, full-ring stops, invalid configuration, each
DMA failure stage, delivery failure, TRAP truncation/reserved bits, missing
backend, and suppression of subsequent fences. These are transport tests,
not validation of physical masking, overflow or reset behavior. The new TRAP
test fails against the original b213997 SDMA executor and passes against the
implementation.

The `TEST_IH_TRANSPORT` variant of `whp_apic_delivery_probe.c` uses the same
SDMA executor and transport with actual WHP RAM and `WHvRequestInterrupt`.
Its event is an explicitly synthetic byte fixture, not a fabricated hardware
default. The delivery callback verifies the completed vector and WPTR writes;
the synthetic guest ISR reads WPTR itself and increments its handler count.
Two events publish pointers 32 and 64 and produce two actual ISR executions.
IF-clear handling and a bounded missing-EOI negative control distinguish
submission from guest delivery. Missing EOI allows publication/submission of
the second event but prevents its handler from running. This tests APIC
acknowledgement only, not IH rearming.

The fixtures now use the structured encoder instead of arbitrary bytes.
`test_ih_original_decoder.py` verifies the SHA-256 of the pinned
`downloads/zork-kernel-amdgpu_ih.c`, extracts `amdgpu_ih_decode_iv_helper`
without edits and compiles it in a minimal host harness. The harness supplies
only the types and little-endian conversion needed by that function; it does
not reproduce the full kernel ABI or run a guest driver. The source hash is
`3a68d06ccbc7447f86b2aac4b24c90aa5d1fa509f4f033abd77eae73a03205b3`.
The test requires that source; missing or changed source fails rather than
skips. The source URL is recorded in `ih-interrupt-contract.md`. Generated
harnesses and binaries stay in ignored `build`.

The unchanged decoder recovers all supplied fields from 4,096 deterministic
test events and advances RPTR by 32 bytes from a nonzero starting position.
An independent exact-byte maximum-field vector checks endianness and field
placement. Invalid field widths, timestamp overflow, null input/output and
output preservation are tested. A deliberate encoded-byte corruption must
make the original-decoder comparison fail. This is direct host-side evidence
for the encoding contract; it does not establish that a physical Gumboz TRAP
would generate those metadata values or that the original guest receives an IRQ.

`test_ih_original_dispatch.py` goes further: it extracts the unchanged pinned
decoder, `amdgpu_irq_dispatch`, `sdma_v4_0_irq_id_to_seq` and
`sdma_v4_0_process_trap_irq` into a host harness. The harness configures a source
table matching `sdma_v4_0_sw_init` and runs the real emulator FENCE/TRAP executor
and IH transport. The original source functions select SDMA0's GFX fence
callback for both 4.1 revisions. The callback checks the actual fence bytes
written before the event was delivered. Wrong-client, wrong-source and
wrong-ring negative controls do not select that callback. No synthetic success
return substitutes for the source dispatch decisions.

The kernel services outside that isolated contract are deliberately **not**
implemented by this test: tracing, KFD and timestamp bookkeeping are stubs;
the fence callback is an observer, not the full kernel fence scheduler. The
test does not run `sdma_v4_0_sw_init` itself, register a kernel IRQ, or execute
Google's driver binary in ChromeOS. This is host-side source-contract evidence.
All five source files are hash-checked before compilation; missing or changed
files fail. Additional pins under the same ChromiumOS `f1167629f209` revision:

| Source | SHA-256 |
| --- | --- |
| `amdgpu/sdma_v4_0.c` | `26fabc51a9925945dfa2332888b81dd59046b144b4433cabb9c2319c6dd5d7a9` |
| `amdgpu/amdgpu_irq.c` | `78a685ab141a3bd99bec460fc8c67becc49552271fdf449cbf173419342ee258` |
| `include/soc15_ih_clientid.h` | `2dd2345bebcdaffb055620ba05dbdb577b26b694fce34744b4e3319eec236575` |
| `include/ivsrcid/sdma0/irqsrcs_sdma0_4_0.h` | `c0215fa8740e4f7a7bfe6708bd45ea07b860fe954091fd698b07a85569b44137` |

Paths are relative to `drivers/gpu/drm/amd/` at
`https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/`.

Both focused and WHP checks are included in the complete native Windows suite.
On 2026-11-20 the complete `scripts/test-windows.ps1` run completed with exit 0
and its final compatibility-success message. Local evidence is
`logs/native-suite-ih-transport.log` and `.exit`. The new host test, connected
WHP test and missing-EOI negative control passed. Both original ChromeOS
serial-login paths passed, as did the STRAP0 and ASF01 stop regressions.
The original GPU probe still stops at the four-byte read at `0xD10034BC`,
before DRM registration. Neither the synthetic guest nor component tests
establish original AMDGPU initialization or DRM availability. No fresh
installation or graphical login was demonstrated.

The subsequent encoder/original-decoder change also passed the complete native
Windows suite with exit 0 on 2026-11-20: `logs/native-suite-ih-encoding.log`
and `.exit`. This includes the two decoder-oracle tests, the structured-event
transport/WHP tests, both original ChromeOS serial-login tests and preserved
STRAP0/ASF01 stops. The original guest still does not reach DRM registration.

The SDMA route and original-dispatch test change passed another complete native
Windows run on 2026-11-20: `logs/native-suite-ih-route.log` and `.exit`, exit 0.
The source-dispatch positive case and three route-corruption controls passed,
as did the connected WHP test and both original ChromeOS serial-login paths.
STRAP0 and ASF01 stops remain preserved. No new original-guest GPU initialization
or graphical functionality was observed.

## Work remaining toward the requested complete capability

The transport removes the absence of a tested publication/delivery mechanism.
The next binding must derive exact event metadata, PCI routing and IH control
state for the supported GPU revision, then implement masking, acknowledgement,
rearming and overflow using applicable evidence. A generic callback that always
authorizes delivery cannot replace that controller. The unknown STRAP0 and
VRAM contracts, original firmware ASF01 stop, rendering and scanout remain open.

The [restricted controller](ih-controller.md) adds enable gates and an explicit
one-event/full-acknowledgement cycle. Its WHP test obtains acknowledgement from
the synthetic guest rather than directly advancing RPTR in the host harness.
Unsupported lifecycle transitions still reject; this is not production IH MMIO.
