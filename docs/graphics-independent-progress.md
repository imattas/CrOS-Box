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
`powershell -NoProfile -ExecutionPolicy Bypass -File vmm/test-windows.ps1`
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

The next independent engineering candidate is resumable **memory-only** waits
inside indirect buffers, with retained child execution state, no replay of
prior writes, strict ring/IB memory protection and no inherited register
privilege. Establish the child-state ownership and reset contract before adding
it. The next guest-integration dependency remains evidence for the coherent
Gumboz profile; adding more predicates cannot remove it.
