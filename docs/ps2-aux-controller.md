# Optional AUX endpoint in the PS/2 controller model

Follow-up: [the generic PS/2 mouse](ps2-mouse.md) now attaches this endpoint
explicitly in WHP. The initial component-only evidence below remains separate.

The existing controller/keyboard model now supports an explicitly attached AUX
endpoint. It preserves a byte's keyboard, controller or AUX provenance in the
shared 16-byte queue. No mouse device is implemented and the WHP command line
does not attach this endpoint yet. `--ps2-keyboard` remains keyboard-only, with
its existing `i8042.noaux` requirement.

## Implemented transitions

- A7/A8 inhibit/release the AUX receive clock. New external bytes are rejected
  while inhibited; output already queued remains readable and interruptible.
- D3 stages the next data write as real AUX output, including when the external
  clock is inhibited. The byte is not a synthetic successful test response.
- D4 stages a real outgoing device byte. IBF stays set until the owner consumes
  it with `ps2_keyboard_aux_take`. No ACK, identity or self-test result is created.
- Status bit 5 follows the head byte's AUX tag. With their respective enables,
  AUX output signals IRQ12 and keyboard/controller output signals IRQ1. Reading
  data lowers the interrupt and rearms the route appropriate to the next byte.
- Masking retains pending data; unmasking signals it. AUX bytes do not replace
  the keyboard's resend history or trigger its reset-ACK transition.
- Controller data writes can complete while keyboard BAT is pending, without
  completing that self-test. Keyboard device commands still reject that state.
- Full queues and unsupported operations fail without partial mutation. A
  rejected D3 data write remains pending and can succeed after space is freed.

The separate device owner supplies bytes through `ps2_keyboard_aux_receive`.
All operations use the VM's existing serialized ownership model. The owner
must not use pointers into the controller as output storage.

`ps2_keyboard_reset` is an **owner-driven model lifecycle operation**, not an
emulation of the controller's AA command or a claim about chipset warm-reset
semantics. It resets internal keyboard/controller state, discards queued output
and outgoing data, masks interrupts, and retains endpoint/callback attachment.
It does not reset an external mouse device; that lifecycle belongs to its owner.

## Evidence and deliberate boundaries

IBM's [October 1990 controller reference](https://www.ardent-tool.com/docs/pdf/ibm_hitrc07.pdf),
printed pages 4–11, documents output provenance, interrupt enables/consumption,
clock inhibition, and D3/D4. The AUX-enabled profile rejects reserved command-byte
bits 3/7 and unsupported translation bit 6. The older keyboard-only profile's
accepted control-byte set is preserved. Attachment rejects an already-set bit 3.

The outgoing mailbox models the interval until a device owner accepts a complete
byte, not physical serial clocks. D4 while the AUX clock is inhibited, new ingress
during an outstanding transmission, and host writes while IBF is set are explicit
unsupported cases. A9 diagnostics, MUX, electrical parity/timeouts and buffering
beyond the bounded queue are not implemented. Physical overflow behavior is not
inferred from the queue limit.

The existing keyboard command model remains conservative: parameter commands
share a pending-command slot, and keyboard commands reject unread controller/AUX
responses rather than discarding them. Complete concurrent keyboard/mouse command
traffic requires separating keyboard parameter state from controller state before
claiming general interactive compatibility. No motherboard-specific AUX identity
or physical Eve touchpad equivalence is asserted.

## Validation

`test_ps2_aux.c`, included in the native build, tests actual queue/IRQ effects,
mixed provenance, masking/rearming, loopback, outgoing IBF state, clock gating,
resend isolation, reset, bounds and rejection preservation. The existing keyboard
tests pass. Four compiling mutations—lost AUX tag, lost IRQ, lost TX busy state,
and polluted keyboard resend history—are rejected. Clang analysis reports zero
diagnostics.

`python vmm/tests/test_eve_aux_contract.py` hashes and compiles nine original
Eve `i8042.c` helpers at `ca5ac6161115`, then runs their actual AUX discovery path
against this model's ports. The original 5A loopback, clock-bit checks and A5
IRQ test pass without no-loop or IRQ-test bypasses. Suppressing delivery makes
the original helper return failure and clean up its queued byte.

That harness substitutes host locks, scheduling and an IRQ callback; it does
**not** establish WHP interrupt delivery, a real 250-ms deadline, mouse-driver
initialization or evdev events. The original source and model remain separate.

The native Windows suite exited 0 with its terminal success marker. Both current
installed ChromeOS boot logs contain init, dm-verity, TPM readiness and serial
login; STRAP0 and ASF01 stop tests passed. The original-source gate was added to
the suite while that run was underway and passed separately, as did the final
additional BAT-mask assertions. Runtime device code did not change during the
suite. Results and baseline hashes are recorded in the
[evidence manifest](ps2-aux-controller-evidence.json). No new original guest
pointer integration or graphical-login result follows from this milestone.

## Next dependency

Implement the separate mouse command/reset/motion model and resolve independent
keyboard/controller parameter ownership. Then attach the endpoint explicitly,
prove original AUX IRQ discovery under WHP, and verify original evdev motion and
button events from Windows input. The [pointer contract](eve-pointer-contract.md)
and independent [Chrome renderer failure](eve-ui-rendering.md) remain applicable.
