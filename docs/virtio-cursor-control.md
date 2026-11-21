# VirtIO cursor queue adapter

The separate virtio_gpu_cursor_control entry point handles the original Eve
driver's 56-byte UPDATE_CURSOR and MOVE_CURSOR requests on queue 1.
It is not wired into the WHP dispatcher yet: cursor packets there still stop
explicitly until the Windows presenter can consume the resulting cursor state.

UPDATE applies the existing resource snapshot/position operation. MOVE changes
position while ignoring resource, hotspot and trailing unused fields. Unknown
opcodes, malformed lengths, contexts, flags, reserved position/header fields,
invalid resources/scanouts/hotspots and unsupported core lifecycle operations
fail without publishing completion. Cursor fences are explicitly unsupported.

The original Eve driver supplies one output scatterlist and no input
scatterlist. This adapter therefore publishes a used entry with length zero,
after applying the operation. It does not write a synthetic response into
memory the guest did not offer. Completion uses the existing PCI/common/split
queue path: bus-master and DMA policy checks precede effects; used.idx is
published before IRQ delivery; available-ring interrupt suppression and ISR
acknowledgement retain their real transport semantics.

## Evidence

[Original Eve queue submission](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/ca5ac6161115/drivers/gpu/drm/virtio/virtgpu_vq.c)
passes outcnt=1 and incnt=0 in virtio_gpu_queue_cursor.
The matching plane implementation waits for the resource transfer before
updating the cursor. Source hashes and the standard's command definitions
are recorded in [the resource-core documentation](virtio-cursor-core.md).

This is a compatibility path for those output-only commands, not an
implementation of every response arrangement permitted by the standard.
It does not advertise fencing or accept unsupported cursor commands.
The caller must copy the request through pci_take and serialize queue, RAM
and resource operations, as required by the existing control adapter.

## Tests

The existing control test now additionally exercises queue 1 with real PCI
transport, split-ring metadata and resource pixels:

- Update copies transferred resource pixels; the IRQ callback checks the
  pixels, position and already-published used index.
- A denied used-index write or disabled PCI bus mastering prevents both
  cursor effects and completion. The same pending request succeeds only
  when the gate is restored.
- Twelve moves wrap the eight-slot ring while preserving the resource and
  accepting deliberately nonzero unused fields.
- Suppressed interrupts produce no IRQ/ISR bit; ordinary completions produce
  one and ISR reads deassert it.
- Invalid resource, fence, context, scanout, hotspot, lengths and opcode leave
  guest memory unchanged and the request pending. Hide permits resource
  destruction afterwards.

The test initially failed on the missing entry point, then passed after
implementation. Three temporary mutations (skipped cursor effects, wrong
queue, and rejection of ignored MOVE fields) were rejected. Clang static
analysis found no diagnostics.

The full native Windows suite exited 0 with its terminal success marker in
logs/native-suite-virtio-cursor-control.log. Both fresh Gumboz baseline logs
contain original init, dm-verity, TPM readiness and serial login. Existing
STRAP0 and ASF01 stop regressions passed. The
[evidence manifest](virtio-cursor-control-evidence.json) records source hashes,
the suite log and preserved boot-log copies. No original guest has exercised
this adapter, and no visible cursor or graphical-login result is claimed.

The subsequent [cursor presentation work](virtio-cursor-display.md) connects
this adapter to WHP and tests the original driver's visible cursor. The results
above describe this adapter's original checkpoint; Eve's missing guest renderer
remains independent.
