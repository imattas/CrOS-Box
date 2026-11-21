# Kaby Lake DP clock arithmetic and startup boundary

The next input to the progressive plane timeline cannot be the DPLL link-rate
field directly. This audit executes the original pinned i915 arithmetic and
separates a configured rate from a running physical clock. It adds no device
registers, lock acknowledgements, guest driver or graphical-login capability.

## Reproducible source execution

Run from the repository root:

```powershell
.venv-tools/Scripts/python.exe vmm/tools/trace_kbl_dp_clock.py
```

The probe checks SHA-256 before extracting unchanged C functions from the
preserved Hatch kernel sources at revision `a4b7ca125cbd`. It compiles a temporary
host executable using clang and removes it afterwards. No Google binary changes.

Sources:

* [intel_dpll_mgr.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/display/intel_dpll_mgr.c),
  SHA-256 `9e0b5b52f7637202b508e3bb257e61f1c4106126caae47e706a4e3dc414f4441`:
  `skl_ddi_lcpll_get_freq`.
* [intel_display.c](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/display/intel_display.c),
  SHA-256 `fcd79f57b701abf39efb98b48fb008fa68f88dac0d945ac3a307052f98e30e3f`:
  `intel_reduce_m_n_ratio`, `compute_m_n`, `intel_link_compute_m_n`,
  `intel_dotclock_calculate`.
* [i915_reg.h](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/i915_reg.h),
  SHA-256 `9f7a8fdae0a6d81e6eb88a8202d484c4056c211abd4811d2c9c4e7d50601efd4`:
  original rate and M/N definitions.

The fixture supplies integer helper equivalents, plain state structures and a
warning counter. FEC and nonconstant-N helper branches abort if reached. This
does not run a whole kernel, MMIO sequence or firmware startup.

## Established configured-rate contract

Intel's [KBL register PRM, part 1](https://kiwitree.net/~lina/intel-gfx-docs/prm/kbl/intel-gfx-prm-osrc-kbl-vol02c-commandreference-registers-part1.pdf)
revision 1.17, printed pages 528–536 and 1121–1122, was inspected locally.
SHA-256: `c6fcd0256fe9dcc51695d68e7a12e19a87e17b40004ff23277f1a452caa72faf`.
Gitiles web-tool access failed; the preserved hash-checked sources were read
locally. The PRM's DPLL frequency names are not pixel-clock frequencies.

| DPLL_CTRL1 rate code | PRM rate name (MHz) | Driver DP symbol clock (kHz) |
| --- | ---: | ---: |
| 0 | 2700 | 540000 |
| 1 | 1350 | 270000 |
| 2 | 810 | 162000 |
| 3 | 1620 | 324000 |
| 4 | 1080 | 216000 |
| 5 | 2160 | 432000 |

The driver reconstructs pixel-clock kHz as `ceil(link_m * link_freq / link_n)`.
Its normal non-FEC DP configuration uses link N `0x80000`, with integer-truncated
M. The result is a rounded configuration readback, not a physical clock phase
or proof that writing M/N synthesizes the source clock.

The probe passes 64 fixtures across all six rates, pixel clocks 25175, 40000,
65000 and 148500 kHz, and one/two/four lanes where 24-bpp payload fits. It checks
original M/N generation, 24-bit bounds, symbol-rate decoding and rational
readback. Every fixture's decoded pixel rate differs from its link rate. The
reconstructed value is within 1 kHz below the requested integer pixel rate for
these fixtures; this is not a universal accuracy guarantee. Reserved codes 6/7
warn and return zero; zero N returns zero. Those are driver observations, not
permission for an emulator to accept an invalid clock configuration.

## Startup and routing still required

The PRM explicitly distinguishes requested PLL enable (bit 31) from read-only
lock (bit 30 in LCPLL controls). `skl_ddi_pll_enable` programs configuration,
enables the PLL, then polls DPLL_STATUS for lock. Its timeout cannot establish
a physical lock latency. DPLL0 also supplies CDCLK; its special driver callbacks
cannot be generalized into an always-locked power-on model.

DPLL_CTRL2 at `0x6c05c` maps each DDI port to a PLL, with programming overrides
and separate clock-off bits. It resets globally and is not reset by device-2
FLR. LCPLL1_CTL at `0x46010` has the same explicit FLR exception. Frequency and
mapping cannot be treated as independent from clock gating and active users.

The next implementation should establish a clock-routing owner that tracks
configured PLL selection, port gates and actual readiness separately, with
explicit unsupported results for unmodeled startup prerequisites. Before
feeding elapsed pixel ticks to the timeline, establish the source pixel-clock
generation contract and actual enabled transcoder phase. Do not substitute
rounded kHz readback for that contract or assert lock on every enable write.
This audit does not prove a matching Eve GPU identity, PLL startup, DDB readiness,
DisplayPort training, or a complete Intel display path.

## Validation scope

The source probe compiled with warnings-as-errors and exited 0 with 64 fixtures.
Its pinned-source mismatch path was also checked and rejects before compilation.
No device-model code changed, so the native Windows suite and original guests
were not rerun for this audit. Existing serial-login, VirtIO console and explicit
STRAP0/ASF01 results remain prior evidence; no new i915/DRM or graphical-login
integration is claimed. The overall ChromeOS VM goal remains unfinished.

Follow-up: the [manual DPLL port-routing model](kbl-dpll-routing.md) implements
selection/gate storage and documented reset behavior, while leaving actual PLL
readiness and automatic routing unresolved.
