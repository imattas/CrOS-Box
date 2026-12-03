# Power-gated plane access and timed updates

`kbl_display_domain` connects the existing power-well, plane-latch, pixel-clock
timeline and GGTT pixel fetch components behind one owner. It enforces actual
PG1 state for plane-1/A access and prevents a power cycle from silently reusing
a stale plane snapshot.
It is standalone host hardware-model integration, not a guest-visible Intel GPU.

## Published hardware contract

Intel's [KBL register PRM, part 2](https://kiwitree.net/~lina/intel-gfx-docs/prm/kbl/intel-gfx-prm-osrc-kbl-vol02c-commandreference-registers-part2_0.pdf)
revision 1.17, printed pages 696–699, states that accesses to registers in a
disabled well complete with zero read data and dropped write data. The plane
register entries label plane-1/A as PG1, with soft reset. The PDF SHA-256 is
`542454f3c013ab291296b9fb26cbc9fe16c465783f7436fe43e728dcde01de8f`.
The local register entries and power-control text were inspected directly.

This adapter recognizes only the six addresses already covered by the
[plane-latch model](kbl-plane-latch.md): CTL `0x70180`, STRIDE `0x70188`, SIZE
`0x70190`, OFFSET `0x701a4`, SURF `0x7019c` and SURFLIVE `0x701ac`. Other
addresses and non-DWORD accesses still fail explicitly, even while PG1 is off.
The complete source and field evidence for the underlying plane operations is
retained in that model's documentation.

## Implemented state and access behavior

The domain privately owns the [power-well state](kbl-power-wells.md) and a copy
of its plane latch. Callers cannot retain a writable power-model pointer that
would bypass plane lifecycle checks. CTL1/CTL2, external requests, fuse reports
and completion events go through the domain APIs.

While actual PW1/PG1 state is off, supported plane reads return zero and writes
complete without changing or queueing plane data. Invalid register payloads are
also dropped in that state: the powered-down register never consumes them.
Requests to turn power on do not change this behavior until completion is
reported by the power owner. Powering Misc I/O does not enable PG1 access.

Once PG1 is on, the adapter requires an explicit plane-state handoff. It checks
the snapshot with the existing latch validation and copies it into private
storage. The owner must establish that this snapshot is current and coherent;
the adapter does not discover hardware state or perform reset/restore work.
A second handoff cannot replace an existing live binding.

After binding, MMIO, pipe/vblank events and pixel fetches use the existing latch
and GGTT implementations. Powered reads of ordinary buffered registers remain
unsupported; only the existing SURFLIVE readback is provided. Memory-policy and
DMA checks remain in force, with additional protection against buffers/RAM or a
memory descriptor overlapping any part of the domain object.

### Timed plane updates

A fresh binding initially accepts owner-reported actual vblank events. The
owner can instead configure the [progressive pixel-clock timeline](kbl-vblank-timeline.md)
with an active DP/eDP timing snapshot and an explicitly established phase. PG1,
the plane binding and the enabled pipe must already be valid. The owner must
establish stable pixel-clock/routing state and the timeline's other prerequisites;
this API does not synthesize PLL lock, frequency or a reset phase.

In clocked mode, supplied elapsed pixel ticks advance the private timeline and
trigger the actual plane latch at its documented vblank boundary. Raw/manual
vblank calls are rejected, preventing two event sources from advancing the same
plane. Live timing replacement is rejected. Malformed timings, bad phase,
aliased inputs and advances larger than one frame fail without consuming a flip.
No wall-clock timer, timing MMIO, interrupt or physical frame counter is added.

An explicit clock-loss report invalidates synchronization without consuming a
pending plane update. Disabling a clocked pipe also invalidates its phase;
re-enabling the pipe does not restore it. Tick advancement, manual vblank delivery
and pixel fetching remain blocked until a fresh timing/phase handoff. Fetch
rejection leaves destination bytes untouched and invokes no memory-policy callback.
This is a conservative supported boundary, not a statement that physical prefetch
necessarily stops when the pixel clock is interrupted. A repeated
enabled-pipe report preserves synchronization because it does not report a stop.
Actual pipe disable still has the latch's separately documented update behavior.

Power-off invalidates both plane binding and timing. A fresh plane binding may
again use owner-reported manual events, but cannot reuse the old timed phase;
tick-driven operation requires a new timing handoff. These are lifecycle checks
on owner observations, not a manufactured hardware resume/reset sequence.

Supported shutdown requires a known, disabled pipe and plane with no pending
armed update. Releasing the final PW1 request while the plane is active or
unknown fails atomically. Holding power through another requester still works.
New plane writes and execution events are rejected while shutdown is pending;
SURFLIVE can still report the current state until actual power-off completes.
These are conservative supported-sequence restrictions, not invented physical
error/status bits. They cover only the modeled plane-1/A: the owner must also
establish quiescence of every other PG1 consumer before completing power-off.

Completed PW1 power-off invalidates the binding. A subsequent power-on cannot
resume plane access or fetching until a fresh handoff is supplied. The soft-reset
tag does not establish retention across a power cycle, so the adapter neither
restores old contents nor manufactures reset defaults on power-up. Complete GPU
reset and platform suspend/resume remain outside this component.

## Validation

The new regression first failed to link against the missing domain API. It now
checks powered-down zero reads/dropped writes, pending enable, invalid handoffs,
unknown-state shutdown rejection, and supported address/width boundaries.

Two real GGTT mappings point at distinct RAM pixel patterns. The test observes
the first pattern, arms a surface update, confirms it remains unchanged before
vblank, and observes the second pattern after vblank. It then disables the plane
and pipe, exercises BIOS-held power and final release, and checks that off/stale
fetches leave the destination untouched without invoking memory-policy callbacks.
Re-enabling PG1 cannot replay off-state writes or reuse the previous binding.
Alias tests cover MMIO buffers, pixel outputs, RAM and the memory descriptor.

The original power-domain tests reject four mutations: retaining the old binding,
binding automatically on power completion, exposing old SURFLIVE data while off, and treating unknown
plane state as quiescent. Static analysis reported no diagnostics. The test is
included in `scripts/build-windows.ps1`. The complete native Windows suite exited 0 with
its final success marker in `logs/native-suite-kbl-display-domain.log`. Focused
output is in `logs/kbl-display-domain-focused.log`; static-analysis output is in
`logs/kbl-display-domain-analysis.plist`.

Both fresh original Gumboz installed-system logs contain `Run /sbin/init as init
process`, dm-verity, `TPM ready` and `localhost login:`:

* `logs/9735d85-installed-boot.log`, SHA-256
  `aeaa3ff87b397dc1cac8ebe5eb1d8047c6025c2b9bc002df25c19efe09c10400`.
* `logs/9735d85-fresh-boot.log`, SHA-256
  `028359f19c846c337691138da1f7b8216760ff0e9e13a96d0ad5f120fb464432`.

Eve startup/console and explicit GPU/firmware-stop regressions also passed.
Those are existing-path compatibility checks; they do not establish original
guest use of this new standalone adapter.
These prior-run logs were preserved under commit-specific names after verifying
their recorded hashes, before the subsequent run overwrote the canonical paths.

The subsequent clocked-domain regression exercises real pixel patterns one tick
before and exactly at tick 383856 of a 420000-tick 640x480 fixture frame. The
timing formula and pinned source evidence are retained in the timeline document.
The test also covers zero ticks with a pending flip, a full-frame wrap, oversized
advances, live rephase rejection, mixed event-source rejection, clock loss with
a pending flip, malformed resynchronization, pipe disable/re-enable and a full
power cycle. Six new mutations are rejected: accepting mixed events, ignoring
clock loss, retaining phase over pipe disable, allowing live rephase, allowing
unsynchronized DMA and moving vblank one tick early. Static analysis reported no
diagnostics.

The historical full-suite/log evidence above belongs to `9735d85`. The subsequent
full native Windows run exited 0 with its final success marker in
`logs/native-suite-kbl-clocked-domain.log`. The unsynchronized-fetch guard was
tightened after that run's initial build; the final component was separately
rebuilt and its complete focused test rerun successfully, followed by all six
mutation checks. No main-VM device attachment changed. Final focused output is
`logs/kbl-clocked-domain-focused.log`, with clean final-source analysis in
`logs/kbl-clocked-domain-analysis.plist`.

Both new original Gumboz boot logs again contain original init, dm-verity, TPM
readiness and serial login. Preserved copies, distinct from the canonical paths
overwritten by future regressions, are:

* `logs/kbl-clocked-domain-installed-boot.log`, SHA-256
  `1774dca529b6570e898c00f33967631634021c50930b04fe67c50b06806990ca`.
* `logs/kbl-clocked-domain-fresh-boot.log`, SHA-256
  `d00d2d78eda055e4d8381258629d10cfdd50a3baec95e4c9d403f6b1ca12c3d6`.

Eve startup/console and STRAP0/ASF01 stop regressions also remained passing. None
of those guest results demonstrates use of the new clocked Intel domain.

## Remaining integration work

PG0 accessibility, power/fuse completion, current plane-state handoff and real
pipe/clock events are still owner responsibilities. The adapter does not supply
PCODE approval, PLL lock, a transcoder, an Intel PCI identity or a renderer.
The private latch now has a power-checked timeline, but an actual clock source
and its startup sequence remain unimplemented. No original
guest has initialized this device, created Intel DRM nodes or reached graphical
login through it. Existing VirtIO console support and its missing guest renderer
remain separate. STRAP0 and ASF01 handling is unchanged.

## Atomic frame extraction

The display domain now exposes `kbl_display_domain_frame`, which stages every
row through the documented linear-plane GGTT fetch path before copying anything
to the caller. It rejects insufficient capacity, unsupported geometry, aliasing,
and any failed row read without partially modifying the output buffer. This is
component-level scanout infrastructure for a future presenter; it does not add
an Intel DRM attachment or claim original guest initialization.
