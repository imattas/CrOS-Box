# Clock startup depends on PCODE and actual lock state

The next owner for the [manual port-routing model](kbl-dpll-routing.md) needs
more than a programmed DPLL rate. Executing the pinned driver's failure paths
establishes two important constraints: PCODE refusal prevents CDCLK programming,
but a PLL-lock timeout does not prevent the driver from updating its cached VCO.
Neither a cache value nor continued driver execution proves physical readiness.

## Sources and platform scope

The original Hatch kernel revision `a4b7ca125cbd` selects `skl_cdclk_funcs` and
`skl_display_core_init` for display version 9 after the separate BXT/GLK branch.
This is the relevant SKL/KBL-style sequence, not a universal Intel GPU contract.

* [intel_cdclk.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/display/intel_cdclk.c):
  SHA-256 `9c4452ebf5d7ca4d11ccd794d15ebf97e89fa03ca500f44be9c8f626d87b446f`.
* [intel_display_power.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/display/intel_display_power.c):
  SHA-256 `bb89487936ccfff6abd951c30cf1e19841082746958213ec6463f5201d26152c`.
* [i915_reg.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/i915_reg.h):
  SHA-256 `9f7a8fdae0a6d81e6eb88a8202d484c4056c211abd4811d2c9c4e7d50601efd4`.

Sources were retrieved through Gitiles and inspected locally. They establish
software expectations, not physical PLL lock latency or PCU approval policy.

## Observed sequence

`skl_display_core_init` disables display DC states, enables the PCH reset
handshake where applicable, enables PG1 and Misc I/O, initializes CDCLK, then
enables DBUF. Resume also loads the DMC program. The route register cannot
substitute for any of those resources.

`skl_set_cdclk` first calls `skl_pcode_request` with command `0x7`, request `0x3`,
and readiness mask/value `0x1`. A nonzero result logs an error and returns before
clock MMIO writes. This is a higher-level helper contract; the probe does not
implement its mailbox transactions or the conditions under which PCU may approve.

When changing VCO, the driver programs CDCLK fields and a temporary divider-mux
override, configures DPLL0, requests enable and polls LCPLL1_CTL lock. It then
finishes the CDCLK workaround sequence, notifies PCU of the voltage level and
calls the hardware-readback routine. The source's timeout arguments are polling
limits, not evidence that lock automatically occurs at those times.

On lock timeout, `skl_dpll0_enable` still sets `display.cdclk.hw.vco` and the
preferred VCO. Its caller still reaches notification and readback. Conversely,
`skl_dpll0_disable` clears cached VCO even if its lock-clear poll times out.
Actual enable, actual lock, cached configuration and readiness must remain
separate states in the future owner.

## Reproduction and results

```powershell
.venv-tools/Scripts/python.exe vmm/tools/trace_kbl_clock_startup.py
```

The probe hash-checks source and register definitions, compiles unchanged clock
functions with clang warnings-as-errors, and executes four failure fixtures:

1. PCODE refusal: zero register writes, posting reads, PLL polls or notifications.
2. 8100-MHz VCO lock timeout: cache changes; notification/readback are reached.
3. 8640-MHz VCO lock timeout: the same behavior with the alternate rate code.
4. Unlock timeout: cached VCO clears while the fixture's lock bit stays set.

All four fixtures passed. The harness's dependency outcomes are scripted test
inputs, not device responses. MMIO storage never creates a lock bit. The final
readback callback only records invocation; it deliberately does not manufacture
hardware state. Power-well initialization is a static source observation, not
executed by this harness. No physical clock frequency or phase is tested.

## Implementation consequence

Before connecting the timeline, establish the PCODE mailbox transaction and
approval contract plus the power-well/DPLL state owner. Reject unsupported
requests instead of returning readiness merely because the driver requested it.
Do not feed the timeline from the driver's cached VCO after a timeout. The
source also leaves DDB, display power and downstream link training as separate
prerequisites; this audit does not establish them.

Only a source probe and documentation changed. No Windows device code or guest
software changed, so no new full-suite or original-guest boot is claimed. The
passing suite at `652065a` remains prior compatibility evidence. Original Intel
driver initialization and graphical login remain unachieved; the overall VM goal
is active.

The [mailbox protocol probe](kbl-pcode-protocol.md) now verifies busy handling,
write order, completion/status decoding and acknowledgement masking. In
particular, echoing the request would falsely satisfy the CDCLK acknowledgement
predicate; a real PCU state owner is still required.
