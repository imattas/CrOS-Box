# Kaby Lake display power-request ownership

`kbl_power_well` models BIOS/driver request ownership, pending transitions and
shared read-only state for seven documented display power resources. Requests
do not automatically produce successful power status. A separate power owner
must report completion after establishing the resource's real modeled readiness.
This component does not implement that supply/controller or attach an Intel GPU.

## Register evidence

Intel's [KBL register PRM, part 2](https://kiwitree.net/~lina/intel-gfx-docs/prm/kbl/intel-gfx-prm-osrc-kbl-vol02c-commandreference-registers-part2_0.pdf),
revision 1.17, printed pages 696–699, defines PWR_WELL_CTL1 (`0x45400`) and
PWR_WELL_CTL2 (`0x45404`), their zero defaults, PG0 placement, global reset and
FLR exclusion. SHA-256 of the inspected PDF:
`542454f3c013ab291296b9fb26cbc9fe16c465783f7436fe43e728dcde01de8f`.

| Resource | Request bit | Read-only state bit |
| --- | ---: | ---: |
| Miscellaneous I/O | 1 | 0 |
| DDI A/E I/O | 3 | 2 |
| DDI B I/O | 5 | 4 |
| DDI C I/O | 7 | 6 |
| DDI D I/O | 9 | 8 |
| Power well 1 | 29 | 28 |
| Power well 2 | 31 | 30 |

Requests from all sources are ORed. A resource remains requested until the last
owner releases it. The PRM prohibits changing a resource's request during its
transition and requires PG0 fuse-distribution readiness before PW1, PG1 readiness
and enabled PW1 before PW2, and PW2 shutdown before disabling PW1.

The pinned [intel_display_power_well.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/display/intel_display_power_well.c)
also identifies KVM/debug requester registers. Source SHA-256:
`1e3a42a80d989fbe013e52f7ad97f05139b0bb2287a661db9c39fc2c41168df1`.
The implementation therefore accepts a separate combined external-request mask;
it does not assume BIOS and driver are the only possible requesters. CTL3/CTL4
MMIO and their reset semantics remain unsupported.

## Implemented transitions

Reads return that register owner's requests plus the shared actual-state bits.
Writes update only request bits. RO state bits cannot grant or remove power;
reserved bits and unsupported widths/addresses fail. Changes to any resource
whose combined requested state differs from actual state fail atomically. A
write to a different resource can proceed if its own dependencies are satisfied.

The completion API accepts only a pending transition and its matching target.
Wrong-target and duplicate completions fail. Request arbitration and completion
both validate PW1/PW2 dependencies. Releasing one owner while another still holds
the resource leaves it enabled, with no spurious disable completion. Reported
state appears consistently in both control registers.

Fuse readiness is a separate owner input. PG1 readiness is accepted only while
PW1 is on. Its token expires when PW1 powers off, so a later PW2 request needs
fresh readiness. This is conservative invalidation of an owner observation, not
a claim about FUSE_STATUS register reset values. No fuse distribution is executed
or acknowledged by this component. PG0 loss and complete fuse-reset sequencing
remain unsupported; readiness cannot be cleared arbitrarily through the API.

Construction explicitly requires a quiescent configured platform with all
requesters/resources off, including external owners. It is not discovery of real
firmware power state. Device-2 FLR retains the component state. The complete global
reset of supplies, fuses and external owners is outside this model; construction
must not be used to pretend that global hardware reset has finished.

The owner serializes calls and must provide PG0 accessibility, resource sequencing
and genuine completion events. The component rejects invalid state, null/aliased
MMIO buffers and out-of-range resources without partial publication. It does not
choose transition latency or assert clock lock/PCODE approval.

The PRM also documents zero reads and dropped writes for registers inside a
powered-down well. Those downstream register gates are not wired by this change;
they need a complete register-to-well map and a power owner before guest exposure.

## Validation

The focused regression first failed against the unimplemented register accessor.
Passing coverage includes all seven resources, BIOS/driver/external ownership,
pending enable/disable, shared state, fuse prerequisites, PW1/PW2 ordering,
readiness expiration across power cycles, RO state writes, FLR retention and
invalid/overlapping accesses. Five mutations are rejected: lost external holds,
automatic completion, request changes during transitions, FLR clearing and stale
PG1 readiness. Clang static analysis reported no diagnostics.

The host-side original-source probe is:

```powershell
.venv-tools/Scripts/python.exe tools/trace_kbl_power_well.py
```

It hash-checks the pinned power-well source and `i915_reg.h`, compiles unchanged
`hsw_power_well_enabled`, and routes its reads into the actual component. All
seven resources pass pending/completed, BIOS-held and externally-held sequences.
The original query accounts for BIOS requests on PW1 and Misc I/O as a Gen9
DMC workaround; for other wells it requires the driver's own request as well
as actual state. This confirms why aggregate power state and driver ownership
must remain distinct. The probe does not emulate DMC or run the original guest.

The new test is wired into `scripts/build-windows.ps1`. The full native Windows suite
exited 0 with its final success marker in `logs/native-suite-kbl-power-well.log`.
The powered-epoch readiness guard was finalized during the run; the final focused
test and original-source probe were also rerun directly and passed. Clang's
analysis report is `logs/kbl-power-well-analysis.plist`; focused/source output is
in `logs/kbl-power-well-focused.log` and `logs/kbl-power-well-source.log`.

Both fresh original Gumboz installed-system logs contain original `/sbin/init`,
dm-verity, `TPM ready` and `localhost login:`:

* `logs/cros-box-installed-tpm.log`, SHA-256
  `d6c8940cd505ac1d347e71ef3ab93b396d8660a58cc7f48bb96d79b15daf8086`.
* `logs/fresh-20261117-regression-boot.log`, SHA-256
  `a86d38c4b5264eaa5958820be683719a439a9b1a5fb724849649550b3ec50567`.

Eve startup/console and the explicit GPU/firmware-stop regressions also passed.
These are existing-path compatibility results. No original guest has exercised
this standalone power-well model; no new i915, DRM or graphical-login result is
claimed.

## Next integration dependency

Connect the request model to an evidence-backed supply/fuse owner, then gate
mapped display registers using actual well state. Keep the
[PCODE approval dependency](kbl-pcode-protocol.md) separate: satisfying a power
request cannot by itself authorize a CDCLK change. Intel PCI identity, PLLs,
display timing, rendering and guest initialization are still incomplete. Existing
VirtIO console support, missing guest renderer and Gumboz STRAP0/ASF01 remain
separate; graphical login is not achieved.

Follow-up: the [display-domain adapter](kbl-display-domain.md) now gates the
supported plane-1/A registers and pixel fetches with actual PG1 state, requiring
a fresh plane-state handoff after power loss instead of assuming retention.
