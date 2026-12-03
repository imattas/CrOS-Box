# Progressive pixel-clock timeline for plane updates

`kbl_vblank_timeline` turns supplied pixel-clock ticks into the vblank events
consumed by the [plane latch](kbl-plane-latch.md). This replaces manually invoked
events in the new component test with a mode-dependent timing boundary and real
old/new framebuffer observations. It is not a PLL, transcoder register model or
guest-visible timing implementation.

## Timing evidence and important distinctions

The pinned original kernel's
[intel_vblank.c at a4b7ca125cbd](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/display/intel_vblank.c)
contains Intel's timing diagram: double-buffer latching occurs at start of
vblank, at the leading HSYNC edge on the last active line. Frame-start and
vertical-sync events are separately placed. For a progressive mode whose
blank start equals vertical active, the event's pixel-clock position is:

```
(vertical_active - 1) * horizontal_total + horizontal_sync_start
```

For the 640x480 fixture with totals 800x525 and horizontal sync start 656, this
is tick 383856 of a 420000-tick frame, not tick 384000. Source SHA-256:
`2d814d9f1a28117f2da278a9ef8f68c268d6a7d186fcf150a915a7635564169a`.
This is published source/diagram evidence, not a trace from physical Eve hardware.

Intel's [KBL register PRM](https://kiwitree.net/~lina/intel-gfx-docs/prm/kbl/intel-gfx-prm-osrc-kbl-vol02c-commandreference-registers-part2_0.pdf),
revision 1.17, printed pages 958–963 and 973–980, establishes the timing fields,
minus-one encoding, active/blank equality, sync bounds and minimum blank size.
The original [intel_display.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/display/intel_display.c)
programs those encodings in `intel_set_transcoder_timings`; its hash is
`fcd79f57b701abf39efb98b48fb008fa68f88dac0d945ac3a307052f98e30e3f`.
The PRM hash remains
`542454f3c013ab291296b9fb26cbc9fe16c465783f7436fe43e728dcde01de8f`.
The local sources/PDF were inspected; web-tool access to Gitiles failed.

Two tempting shortcuts are specifically excluded:

* PRM pages 548–549 say `PIPE_SCANLINE` is the **output** counter; framebuffer
  fetching may be hundreds of lines ahead. It cannot be used as a direct fetch
  row. The PRM's description of zero on the first active line also cannot simply
  be substituted for the pinned driver's documented raw phase: i915 applies
  offset 1 normally and offset 2 for HSW+ HDMI. This model exposes neither raw
  scanline readback nor that workaround's inverse as invented hardware state.
* PRM pages 949–951 distinguish requested transcoder enable from read-only
  actual state. Enable can be delayed while display buffers are reconfigured.
  The timeline does not set an actual-state bit in response to an enable write.

## Implemented scope

Construction takes an already-active progressive DP/eDP timing snapshot:
HTOTAL, HBLANK, HSYNC, VTOTAL, VBLANK and VSYNC encodings. It rejects reserved
bits, unequal blank/total encodings, out-of-order sync intervals, active width
below 64, blank height below five and an initial phase outside the frame.
These are a supported subset, not a validator for all physical display modes.
PSR/SRD, DisplayPort VDIP GMP, VRR, stereo, interlace, HDMI and scaler operation
are outside this profile (PSR/SRD and VDIP GMP require a larger minimum blank).

The initial phase is an **explicit owner-provided synchronization point**, relative
to the first active pixel. It is not inferred from a hardware reset. The owner
must establish actual enabled transcoder state, power/routing and a stable pixel
clock. It must supply elapsed ticks from that clock and re-establish phase after
a clock discontinuity. No frequency, readiness, disable/resume retention or
live-mode-switch semantics are manufactured here.

Each advance accepts zero through one frame of ticks. It detects the next vblank
in the interval after the old phase through the new phase, including wraparound.
Landing on an edge fires once; a subsequent zero-tick advance does not fire again.
An edge invokes the real plane latch, changing the active mapping used by pixel
fetches. Oversized advances are rejected rather than silently dropping events.
The event total is host bookkeeping, not a physical frame-count register.

Invalid state, stopped-pipe input and event-count overflow fail without changing
the timeline or consuming a pending plane update. The borrowed plane must outlive
the timeline. Calls, mode state, guest writes, memory and mappings are serialized
by the owner. The model does not imply completion of GPU rendering or prefetch.

## Validation

The regression first failed at the unimplemented constructor. Passing tests now
cover one tick before/on/after an edge, zero ticks, a full-frame advance, wraparound,
event overflow, invalid configurations and phase, alias/null arguments, a stopped
pipe, and arbitrary 137-tick subdivisions across three fixture modes. Distinct
GGTT-backed pixel patterns remain old before the boundary and become new at it.

Four temporary mutations are rejected: moving the event to line pixel zero,
delaying it one tick, dropping the plane latch call, and accepting an oversized
advance. Static analysis reported no diagnostics. The new test is included in
`scripts/build-windows.ps1` and the full native Windows suite. That suite exited 0 with
its final success marker. Both original Gumboz installed-system paths reached
serial login with original init, dm-verity and TPM readiness. The Eve console
and STRAP0/ASF01 stop tests passed. Source and log hashes are recorded in the
[companion evidence manifest](kbl-vblank-timeline-evidence.json).

Next establish the clock source/startup/routing contract and connect an actual
owner; resolve buffered register readback, DDB/prefetch and interrupts before
guest exposure. The component does not create an Intel PCI GPU, initialize i915,
provide Intel DRM nodes or reach ChromeOS graphical login. VirtIO console support,
Gumboz STRAP0 and firmware ASF01 remain separate.

The [DP clock source probe](kbl-dp-clock-contract.md) now distinguishes the
configured DPLL symbol rate from pixel-clock M/N readback. Startup, actual lock,
clock routing and initial phase remain requirements before attaching this timeline.

The [display-domain adapter](kbl-display-domain.md) now owns a timeline alongside
its private plane/power state. It rejects mixed event sources and invalidates
phase on clock loss, clocked-pipe disable and power loss. Actual clock generation,
readiness and the initial phase still come from an independently established owner.
