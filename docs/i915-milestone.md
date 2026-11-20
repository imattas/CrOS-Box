# Selected Intel graphics development target

On 2026-11-20 the user selected i915 instead of continuing AMDGPU development.
The graphics target is now Intel Ivy Bridge as used by Link, with Google's
original i915 kernel driver and i965 userspace. i915 is the driver; CrOS-Box
must implement the Intel GPU interfaces it expects. This selection does not
claim that an Intel GPU model exists or that a desktop boots.

Gumboz remains the demonstrated WHP serial-login baseline. Its experimental
AMD GPU and firmware explicit-stop tests remain intact. Do not replace its
PCI identity with an Intel ID while retaining AMD MMIO or ROM behavior.

## Original image evidence

Run `.venv-tools/Scripts/python.exe vmm/tools/inspect_i915_targets.py`.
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
