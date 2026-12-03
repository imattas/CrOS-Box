# Selected Intel graphics development target

On 2026-11-20 the user selected i915 instead of continuing AMDGPU development.
The graphics target is now Intel Ivy Bridge as used by Link, with Google's
original i915 kernel driver and i965 userspace. i915 is the driver; CrOS-Box
must implement the Intel GPU interfaces it expects. This selection does not
claim that an Intel GPU model exists or that a desktop boots.

Gumboz remains the demonstrated WHP serial-login baseline. Its experimental
AMD GPU and firmware explicit-stop tests remain intact. Do not replace its
PCI identity with an Intel ID while retaining AMD MMIO or ROM behavior.

Subsequent [Hatch candidate evaluation](hatch-candidate.md) found an original
newer Intel image whose kernel passes the Link-specific early CPU boundary on
this host and whose recovery userspace starts. It remains a separate candidate:
generic AMD CPU initialization warns, recovery `awk` faults, and its graphics
library exposes Iris. No functioning GPU or installed boot is demonstrated,
and the Ivy Bridge profile has not been relabeled as a newer Intel GPU.

## Original image evidence

The newer candidate now has an independent [Gen9 client GGTT component](gen9-gtt.md):
64-bit PTE translation and bounded RAM transfers checked against the pinned
Hatch encoder. It is not an attached GPU and does not replace Link's Ivy Bridge
format. The Helios platform and original i915 integration gates remain open.

Run `.venv-tools/Scripts/python.exe tools/inspect_i915_targets.py`.
The tool verifies both original image SHA-256 values and both GPT copies,
reads ROOT-A without mounting or changing it, hashes the three module
inventories and lists Mesa drivers. For Link it also extracts the configuration
from the original configs.ko gzip payload. Output is
`logs/i915-target-inventory.json`; no guest binaries are copied into the repo.

Fresh results:

| Image | Kernel | i915 packaging | Mesa drivers |
| --- | --- | --- | --- |
| Gumboz 16805.36.0 | 6.6.143-09594-gf1167629f209 | Not listed in built-in, dependency or alias inventories | radeonsi_dri.so |
| Link 10895.78.0 | 3.8.11 | Built-in; original config explicitly sets DRM_I915 and DRM_I915_KMS | i965_dri.so |

The Link config hash is
`f39a1d107bf025d00a7460ee47bc11184450b6e5674049e58d6a3f5329e64ef8`.
Image hashes and provenance remain in [Link feasibility](link-profile-feasibility.md).
This rules out treating the current Gumboz image as a demonstrated stock i915
target. Adding a foreign i915 module or Intel Mesa files would violate the
unmodified-guest requirement.

## Implementation path

Use the published Link GPU observation `8086:0166` and Ivy Bridge PRMs recorded
in [Link PCI evidence](link-pci-evidence.json) and the feasibility document.
That observation used replacement firmware; it does not establish the selected
Google firmware's initialized GPU state, revision, subsystem IDs or panel state.
The pinned original driver source is kernel
`4e8877d9fb53d62ccb8f1be73f3d11452f6fb495`.

The next graphics implementation work is to derive the original driver's
PCI/BAR, stolen-memory, GTT/GGTT mapping and register-access requirements from
that source and the applicable PRM. Implement those as Intel-specific device
behavior with real memory effects. Then address interrupts, display modesetting,
scanout and command processing in driver dependency order. No Intel register
may delegate to AMDGPU as a convenient response.

Guest integration also requires resolving Link's separately documented CPU
execution limitations on this AMD host. No Intel Windows host is available.
Keep Link's software-CPU track separate; do not pretend Intel MSRs exist merely
by changing CPUID. A different original Intel ChromeOS image may be evaluated
if it provides a better coherent execution target, but must retain its own
image/configuration/firmware provenance.

Acceptance gates remain distinct: component correctness, original i915 probe
and usable DRM/KMS, then original interactive ChromeOS graphical login. None
of the last two gates is demonstrated by this target selection.

## Validation and saved work

The new read-only inventory completed successfully against both preserved
images. No device model or guest software changed, so the native Windows suite
was not repeated for this selection. Its last complete passing result remains
`logs/native-suite-e1000-rx-bus.log` with both original serial-login paths.

The interrupted, uncommitted NIC RCTL work was preserved locally as
`logs/nic-rctl-draft-20261120.patch` and
`logs/test_e1000_rx_lifecycle.draft.c`, then removed from the active worktree.
Its focused test passed, but it never received a full-suite validation and is
not part of the committed device model. NIC work is no longer the active task.

## First Intel memory component: GGTT translation

`ivb_gtt_decode()` implements the Ivy Bridge 32-bit PTE's 4 KiB mapping and
40-bit physical-address reconstruction. `ivb_gtt_transfer()` uses a supplied
coherent host snapshot to perform actual untiled RAM reads/writes, including
cross-page accesses to noncontiguous physical pages. The supported transfer
size is 1..4096 bytes; snapshot count is bounded by the 2 MiB GGTT window.
Small test snapshots are not advertised physical GTT configurations.

Evidence:

- [Ivy Bridge PRM Volume 1 Part 2, sections 2.1.1-2.1.2](https://cdrdv2.intel.com/v1/dl/getcontent/690898):
  one dword PTE per 4 KiB page, address bits 31:12 and extension bits 11:4,
  valid bit 0, attribute bits 3:1.
- [PCI PRM section 1.10](https://cdrdv2.intel.com/v1/dl/getcontent/690914):
  GTT modification window starts at BAR0 plus 2 MiB within a 4 MiB BAR.
- Pinned original `i915_gem_gtt.c`, commit
  `4e8877d9fb53d62ccb8f1be73f3d11452f6fb495`, SHA-256
  `33dff4b3aa65a9c50bf90238e122d2f4e1289a1f2237f94445185ecb6678a5e4`.
  `pte_encode()` constructs the same address format; `gen6_ggtt_bind_object()`
  writes PTEs, reads back the final entry, then requests a translation flush.
  Source URL: https://chromium.googlesource.com/chromiumos/third_party/kernel/+/4e8877d9fb53d62ccb8f1be73f3d11452f6fb495/drivers/gpu/drm/i915/i915_gem_gtt.c

Attributes are preserved as raw bits for the owner's memory policy. No cache
mode is silently converted into another. A mandatory per-span authorization
callback must enforce the platform's protected/stolen-memory and VT-d policy.
All spans and RAM bounds are checked before data changes; later-page failures
leave earlier memory and read output intact. Guest-RAM aliases of host buffers
and snapshots are rejected. This host preflight is not a claim of physical
transaction atomicity or a complete hardware fault-reporting implementation.

The owner must supply known current translations, quiesce concurrent accesses,
establish PCI/aperture/engine gates and perform required invalidation. No MMIO
window, TLB cache, invalidation register, PPGTT, tiling, reset or render engine
is implemented by this component. Invalid PTEs produce explicit unsupported
results; CPU-read behavior for invalid mappings is not guessed.

`test_ivb_gtt.c` covers all 256 high-address extensions, raw attributes, page
offsets, noncontiguous cross-page RAM effects, authorization rejection, invalid
later entries, bounds and host/guest aliases. `test_ivb_original_pte.py` checks
the original encoder's source hash, compiles that unchanged function in a host
harness, and compares address/attribute results at low and high addresses.
Its corrupted-high-bit negative control must fail. Both are mandatory Windows
build checks; neither executes the original ChromeOS guest.

Next: establish the GTT modification-window backing, coherency and translation
invalidation contract before exposing this component through an Intel GPU BAR.
The existing Link CPU and complete GPU/device-profile dependencies remain.

Validation on 2026-11-20: focused C and original-encoder tests passed with
warnings treated as errors. The full native Windows suite returned process
exit 0 and recorded 0 in `logs/native-suite-ivb-gtt.exit`; its matching log
ends with the full-suite success message. Both preserved original ChromeOS
installations reached `localhost login:` in fresh logs. Existing STRAP0 and
ASF01 explicit-stop checks remain passing. No new original-guest i915, DRM or
graphical-login evidence was obtained.

## GTT modification window (2026-11-20)

`ivb_gtt_window` now provides the BAR-relative GTT alias and private GSM
contents, connected to the bounded GGTT RAM-transfer component. Supported
backing sizes are 1 and 2 MiB; the platform owner must validate GGC/BGSM,
reservations, power and PCI decode before dispatching accesses. The component
does not select or claim a complete Link memory layout.

Evidence:

- [Intel Ivy Bridge PRM Volume 1 Part 2, sections 2.1.1 and 4.6.1](https://cdrdv2-public.intel.com/690898/ivb-ihd-os-vol1-part2.pdf)
  specifies aligned dword access and places the table at the start of GSM,
  inaccessible through ordinary direct CPU memory accesses.
- [PCI PRM section 1.10](https://cdrdv2-public.intel.com/690914/ivb-ihd-os-vol3-part2.pdf)
  defines the alias at BAR0 + 2 MiB, with a 2 MiB window, and translation
  invalidation on writes. This component has no translation cache: subsequent
  supported transfers resolve the updated entry directly.
- Intel datasheet 326769-004 sections 2.3.2.6.1 and 2.5.13 establish GSM
  protection and supported GGMS sizes, also decoded by `intel_ggc_sizes`.
- The pinned original `gen6_ggtt_bind_object()` above writes PTEs and reads the
  last entry before writing `GFX_FLSH_CNTL_GEN6` at 0x101008. Synchronous window
  writes support that PTE readback. The separate flush register is **not**
  implemented or acknowledged by this component.

Allocation marks all entries unknown; calloc storage is not presented as a
hardware reset value. Reading an unknown entry fails explicitly. Writing even
an invalid PTE establishes its exact readback, while attempting translation
through it fails. No FLR, power-loss or retention behavior is inferred; an
owner must establish lifecycle semantics before attachment. All calls require
serialized CPU/GPU activity and appropriate engine/flush ordering.

`test_ivb_gtt_window.c` checks posting readback, invalid widths/alignment/ranges,
both GSM sizes, last-entry and bitmap boundaries, unknown versus invalid PTEs,
real cross-page RAM transfers, replacement mappings, policy denial and RAM
bounds. Failed cross-page operations preserve RAM and read buffers. The test
is mandatory in `scripts/build-windows.ps1`. It first failed at the missing PTE write,
then passed after implementation.

Evidence category: host-side component correctness. The window is not yet
attached to a WHP Intel PCI GPU; no new original-guest i915 initialization,
DRM node, scanout or graphical login is demonstrated. Remaining dependencies
include Link CPU execution, coherent device identity/layout, documented flush
register behavior, PCI attachment and the display/render engines. AMD STRAP0
and ASF01 remain unsupported. Next: establish the flush register's read/write
and completion semantics before accepting the driver's full bind sequence.

Validation: the full native Windows suite completed with process exit 0 and
`logs/native-suite-ivb-gtt-window.exit` containing 0. Its matching log ends with
the full-suite success message. Both preserved original ChromeOS installations
produced fresh `localhost login:` prompts; the suite retained the STRAP0 and
ASF01 stop tests. No Google image, firmware or guest binary was changed.

## GTT PCI decode path (2026-11-20)

`ivb_gtt_bus` connects PCI configuration writes to the GTT window. It owns only
PCICMD2 and GTTMMADR, not a complete PCI function. Configuration reset applies
the documented defaults to those registers alone; GSM remains owned separately,
so this is not a whole-device FLR/retention claim.

The [Ivy Bridge PCI PRM, sections 1.3 and 1.10](https://cdrdv2-public.intel.com/690914/ivb-ihd-os-vol3-part2.pdf)
defines command writable bits 10, 2, 1, 0; MAE controls memory response. BAR0 is
a 4 MiB, 64-bit non-prefetchable BAR. Bits 63:39 are reserved RW and must be
zero for addressing. The model preserves their readback during sizing but
rejects memory decoding when they are nonzero. This avoids truncating an
unsupported address into a valid one. BAR relocation changes routing without
changing the private table. Owner-established power, device enable, GSM layout
and address-routing checks remain mandatory in addition to command.MAE.

The mandatory `test_ivb_gtt_bus.c` covers sizing, byte writes, relocation,
memory-disable and platform gates, the last supported 39-bit address, invalid
accesses, command masks, and configuration reset. A PTE written through the
configured BAR drives a real RAM transfer through the existing GGTT component.
The test failed at the initially missing configuration read before implementation.
This is host component integration, not an original guest i915 probe.

The full mapping sequence still stops at flush offset 0x101008. The original
driver source establishes a write of 1 and a subsequent posting read, but not
all hardware readback or completion semantics. Reviewing the accessible
[Ivy Bridge GT Interface PRM](https://www.x.org/docs/intel/IVB/IHD_OS_Vol1_Part6.pdf)
contents did not establish that register's contract; subsequent full-text
queries failed at the document host. A [Broadwell PCI PRM](https://www.x.org/docs/intel/BDW/intel-gfx-prm-osrc-bdw-vol12-pcie_config_registers_0.pdf)
defines a register at that address, but is not evidence of Ivy Bridge behavior;
its zero readback has not been copied into this model. No new guest, DRM or
graphical-login claim follows from this work. Next integration dependencies
remain a complete consistent Intel PCI function and matching flush evidence,
alongside the independently blocked Link CPU path.

Validation completed: `logs/native-suite-ivb-gtt-bus.log` ends with the full
native Windows success message; the process exited 0 and its `.exit` file is
0. Both preserved original ChromeOS installations reached `localhost login:`
in fresh logs. STRAP0 and ASF01 stop checks remain passing. Guest software and
firmware were not modified.

### Exact Gumboz configuration cross-check

The read-only [original image inventory](gumboz-graphics-config-inventory.json)
verifies the full recovery image SHA-256 and both GPT copies, then reads the
installed kernel's `configs.ko.gz`, `modules.builtin`, `modules.dep`, and
`modules.alias` from ROOT-A. It records hashes and the extracted DRM/framebuffer
settings for `6.6.143-09594-gf1167629f209`.

This exact Gumboz build disables i915, VirtIO GPU, SimpleDRM, Bochs, QXL, Radeon,
and Nouveau. AMDGPU and UDL are built in; EVDI is a module. UDL/EVDI presence
does not demonstrate a usable ChromeOS rendering/display path. No drivers were
added or changed. Thus switching this image's PCI device to Intel cannot enable
i915. The separate original Hatch image remains the newer i915 candidate;
its [platform diagnostics](hatch-candidate.md) now establish verified-root and
original init execution, with TPM discovery still incomplete. Neither image
has demonstrated an Intel DRM device or graphical login.

### Independent Kaby Lake source-pixel fetch

The [KBL linear plane component](kbl-plane-fetch.md) now reads actual source
pixel rows through GGTT mappings and memory policy, using an explicitly active
configuration snapshot. Original pinned i915 stride functions provide an
independent encoding comparison. This adds a display data path without claiming
plane-register latching, physical timing, completed flips or guest initialization.
It is not wired into a PCI GPU or the Windows presenter.
