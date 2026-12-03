# Independent graphics capability: SDMA comparison waits

Starting revision: `d00f0ae`. Scope: native Windows host device model; no changes
to Google software, ROMs, PCI identity or the Gumboz profile manifest.

## Selection audit

| Candidate | Evidence and existing implementation | Decision |
| --- | --- | --- |
| Apertures / CPU-visible VRAM | Explicit backing, PCI decode, bounds and FB_EN gates exist; indirect VRAM INDEX/HI lifecycle remains unspecified for the target | Preserve; do not infer a complete Gumboz memory map |
| GPU system memory / GART / MMHUB | UC depth-zero 4 KiB translation, permissions, distinct system/VRAM backing and explicit invalidation already implemented | Exercise this real path in the new synchronization test; do not add a redundant cross-page callback (SDMA already splits transfers) |
| SDMA polling | Packet field layout and predicate encodings published; executor supported only equality | Selected: bounded extension with observable waits, CPU memory changes, fences and ring progress |
| SDMA indirect register writes | Child executor intentionally does not inherit privileged register access | Preserve isolation; missing callbacks are not an implementation oversight |
| Interrupt delivery | A completed fence is not an interrupt; end-to-end routing and fault behavior remain incomplete | No fabricated IRQ/completion |
| DCN1 display | Register inventory exists; clock consumer, lifecycle and scanout remain incomplete | No status values inferred from register names |
| Reset / persistence | Host executor initialization is distinct from physical GPU reset | Preserve distinction; no new physical reset claim |

The selected work does not depend on unknown STRAP0, UMA size, ROM selection or
VRAM reset state. It extends synchronization on explicitly provided, validated
memory/register backends. Tests are meaningful without a physical Gumboz
profile. It does **not** unblock the observed AMDGPU probe: the pinned driver's
`sdma_v4_0_wait_reg_mem` emits equality, which was already supported. The value
is broader independently verified command execution for later graphics work,
not evidence of further original-driver initialization.

## Implemented contract and evidence

Root-stream POLL_REGMEM now supports unsigned 32-bit functions 1–6: less,
less-or-equal, equal, not-equal, greater-or-equal and greater. The observed value
is masked before comparison. Existing restrictions remain: reference bits
outside the mask reject, retry must be infinite (`0xfff`), interval must be
nonzero, addresses aligned, and reads must succeed. No unsupported bits or
unknown registers are silently accepted.

Evidence: the original kernel at `f1167629f209` supplies
`vega10_sdma_pkt_open.h` field positions and `sdma_v4_0_wait_reg_mem` packet
construction. AMD's published
[gem5 predicate implementation](https://github.com/gem5/gem5/blob/795b456636e6cc2f13a858a87e9928ae90ec27b9/src/dev/amdgpu/sdma_engine.cc#L1031)
supplies function meanings and unsigned operands. AMD's
[OSS4 event wait](https://github.com/GPUOpen-Drivers/pal/blob/40af910391fb8c287cb37bf520c41310bf88d405/src/core/hw/ossip/oss4/oss4DmaCmdBuffer.cpp)
supplies infinite retry and interval evidence. These are published source
contracts, not physical Gumboz measurements. See `graphics-discovery.md` for
the existing masked-read and explicit timing contract.

A mismatch preserves a pending packet; no fence or later command executes.
After the explicit interval elapses, a new read decides progress. Read or
translation failures latch the existing explicit stop. Ring RPTR and its memory
writeback advance only over completed packets. No guest-visible reset, timing
frequency, interrupt, or hardware fault register is invented.

## Validation and evidence levels

The initial new truth-table test failed against the old executor at the first
new predicate. After implementation, both focused C executables pass with
`-std=c17 -O2 -Wall -Wextra -Werror`:

- `test_amd_sdma_poll`: memory/register truth tables, unsigned sign boundary,
  zero mask, masked comparison, interval suppression, real fence writes,
  ring prefix non-replay/RPTR writeback, error latch and unsupported predicates.
- `test_amd_gpu_memory`: a CPU changes GART-mapped system RAM; SDMA's ordered
  wait observes it and writes a fence to distinct VRAM. Read permission removal
  stops execution and suppresses that fence.

These establish **component correctness within the stated scope**.

Fresh original-guest probe (`test_gpu_probe_guest.py`, two passing checks):
the original driver enables `0000:00:03.0`, reports RAVEN `1002:15D8`, maps
register MMIO at `0xD1000000`, and lists its IP blocks including `sdma_v4_0`.
It stops at the unsupported four-byte read at `0xD10034BC`. The captured
`logs/gpu-probe-installed.log` reports zero target NVMe reads/writes before the
stop. This is the existing explicit-stop boundary, not successful SDMA
initialization. No new GPU DMA or GPU interrupt delivery is demonstrated;
generic VM interrupt counts are not GPU interrupt evidence. Root mount and DRM
registration are not reached, so `/dev/dri` cannot be inspected from this run.
The command manifest retains original init and dm-verity without `rdinit`.
There is no graphical-login evidence.

Full native Windows validation on 2026-11-20:
`powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-windows.ps1`
completed with exit **0** and the final compatibility-success message.
Local evidence: `logs/native-suite-sdma-comparisons.log` and `.exit` (not
committed). The suite rebuilds and runs both changed C tests; no test-list
change or skip was introduced. It also passed the three firmware-stop tests,
two GPU-probe tests, three installed-boot tests and two preserved-installation
tests. Both `logs/cros-box-installed-tpm.log` and
`logs/fresh-20261117-regression-boot.log` reached `localhost login:` with original
init, dm-verity and TPM-backed persistent state. This did not perform a new
installation. Existing upstream vboot compiler warnings remain; no new device
compiler warnings were emitted by the focused `-Werror` builds.

Thus the baseline original-guest execution remains demonstrated, while **guest
integration of the new comparison predicates** and **functional graphical
completion** are not demonstrated.

## Remaining dependencies

The original guest still requires a coherent Gumboz GPU identity and complete
VRAM-access contract. Keep the unknown STRAP0 stop and ASF01 firmware stop.
Unconditional/reserved polls, finite retries, HDP and suspended indirect-buffer
polls remain unsupported. GPU interrupts, rendering, DCN1 scanout and interactive
login remain unfinished.

Follow-up inspection of the pinned `sdma_v4_0.c` changes the next priority:
`sdma_v4_0_ring_emit_pipeline_sync` emits its memory wait into the root ring,
and `sdma_v4_0_ring_emit_reg_wait` also uses the root-ring helper. These sites
do not justify prioritizing suspended indirect-buffer waits. Such waits remain
a possible future capability, requiring retained child state without replay,
memory protection and no inherited register privilege.

The stronger original-driver dependency is
[`sdma_v4_0_ring_emit_fence`](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/f1167629f209/drivers/gpu/drm/amd/amdgpu/sdma_v4_0.c):
it writes the fence (two packets for 64-bit fences) and unconditionally emits a
TRAP packet with interrupt context zero. The current executor rejects TRAP.
The same source gates traps with `SDMA0_CNTL.TRAP_ENABLE`; its interrupt handler
uses the IH client ID to select the engine and ring ID to select the queue before
calling `amdgpu_fence_process`. A successful fence-memory write alone cannot
satisfy that path.

Next engineering milestone: establish and implement the applicable interrupt
handler ring format, DMA/write-pointer ordering, interrupt enable/routing and
SDMA trap delivery as a connected component. Verify that the consumer sees the
real fence and event, and that disabled/full/failing paths preserve correct
state. Do not accept TRAP with a no-op callback or equate an arbitrary host
notification with an original-driver interrupt. Board-specific IH configuration
still needs evidence; this inspection establishes the driver dependency, not
the full interrupt hardware contract. The first guest-integration dependency
remains evidence for the coherent Gumboz profile.

The subsequent [IH contract inspection](ih-interrupt-contract.md) establishes
the shared Raven consumer format and separates it from the producer-side
publication, overflow and interrupt-rearm semantics still to be established.

The [subsequent transport implementation](ih-transport.md) connects an optional
SDMA TRAP backend to real vector/WPTR DMA and WHP interrupt delivery. It is a
tested transport substrate; it does not resolve physical IH masking/rearm or
attach the original Gumboz driver to a working interrupt controller.

The [restricted IH controller](ih-controller.md) now implements explicit enable
gates and serialized full-consumer acknowledgement/rearm, including synthetic
WHP guest acknowledgements. Masked arrivals and arrivals with unread work
remain explicit unsupported results; full physical IH lifecycle is unresolved.

## SDMA-to-IH bridge (2026-12-01)

`amd_sdma_ih_bridge` now connects the existing documented SDMA 4.1 TRAP route
to the restricted IH controller. The bridge preserves owner-supplied event
metadata, applies the published SDMA client/source/ring fields and TRAP context,
encodes the 32-byte vector, and submits it through the controller. Consequently
the transport performs vector DMA, write-pointer DMA and interrupt delivery in
that order; masked, pending, DMA-failing and delivery-failing events return
failure without claiming GPU completion. The focused regression test also
acknowledges and rearms the ring before accepting a second trap.

This is component-level evidence only. It does not establish Gumboz STRAP0,
physical IH reset values, original AMDGPU initialization, DRM availability or a
graphical login.

The controller-enabled WHP APIC probe now uses this bridge rather than a
probe-local controller callback. Its synthetic guest still observes two real
fence/TRAP batches, IH write pointers 32 and 64, and guest acknowledgement of
each vector; missing-acknowledgement and failed-fence controls continue to exit
without accepting the later event. This strengthens integration evidence for
the shared path but remains a synthetic guest test, not original AMDGPU boot.

## UDL bulk transport component (2026-12-01)

The UDL protocol component now includes an owner-supplied bounded bulk path.
`udl_bulk_transport_submit` chunks already encoded commands at the configured
endpoint packet size, rejects transfers above the configured maximum, and
stops at the first failed submission without fabricating completion. Focused
tests cover configuration, byte preservation, chunk boundaries, and partial
failure. This remains host-side transport evidence only: no USB host
controller, DisplayLink firmware, guest UDL attachment, or graphical login is
claimed.
