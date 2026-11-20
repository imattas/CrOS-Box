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

Both focused and WHP checks are included in the complete native Windows suite.
On 2026-11-20 the complete `vmm/test-windows.ps1` run completed with exit 0
and its final compatibility-success message. Local evidence is
`logs/native-suite-ih-transport.log` and `.exit`. The new host test, connected
WHP test and missing-EOI negative control passed. Both original ChromeOS
serial-login paths passed, as did the STRAP0 and ASF01 stop regressions.
The original GPU probe still stops at the four-byte read at `0xD10034BC`,
before DRM registration. Neither the synthetic guest nor component tests
establish original AMDGPU initialization or DRM availability. No fresh
installation or graphical login was demonstrated.

## Work remaining toward the requested complete capability

The transport removes the absence of a tested publication/delivery mechanism.
The next binding must derive exact event metadata, PCI routing and IH control
state for the supported GPU revision, then implement masking, acknowledgement,
rearming and overflow using applicable evidence. A generic callback that always
authorizes delivery cannot replace that controller. The unknown STRAP0 and
VRAM contracts, original firmware ASF01 stop, rendering and scanout remain open.
