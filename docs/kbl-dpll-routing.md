# Manual Kaby Lake DPLL-to-port routing

`kbl_dpll_route` implements the documented DPLL_CTRL2 programming register at
BAR0-relative `0x6c05c`. It supplies real stored selection/gate state and readback
for the five DDI ports. It does not implement a PLL, clock lock, pixel-clock
generation, display training, timing advancement or an attached Intel PCI GPU.

## Evidence

Intel's [KBL register PRM, part 1](https://kiwitree.net/~lina/intel-gfx-docs/prm/kbl/intel-gfx-prm-osrc-kbl-vol02c-commandreference-registers-part1.pdf),
revision 1.17, printed pages 532–534 defines the register, default zero, global
reset, explicit exclusion from device-2 FLR, and these fields:

* For port `p` (A–E = 0–4), selection override is bit `3*p`.
* PLL selection 0–3 is bits `3*p+2:3*p+1`.
* Clock-off is bit `15+p`.

Bits 31:24 must be zero; bits 23:20 are reserved. This subset rejects all nonzero
reserved bits rather than assigning undocumented semantics. The preserved PRM
SHA-256 is `c6fcd0256fe9dcc51695d68e7a12e19a87e17b40004ff23277f1a452caa72faf`.

The pinned original kernel's
[intel_ddi.c at a4b7ca125cbd](https://chromium.googlesource.com/chromiumos/third_party/kernel/+/a4b7ca125cbd/drivers/gpu/drm/i915/display/intel_ddi.c)
contains the actual read-modify-write sequences in `skl_ddi_enable_clock` and
`skl_ddi_disable_clock`. Enable clears clock-off/old selection and sets the new
selection plus override. Disable sets clock-off, retaining selection. Source
SHA-256: `b28e61f03740894b9e9575c23d3cac7eca948b46c02d7c056804ad3a19f7390c`.
The source was retrieved through Gitiles and inspected locally.

That source also explicitly leaves unresolved whether override affects both
selection and clock-off. Consequently this implementation rejects changes to
either field unless manual override is set in the resulting register. Removing
override is unsupported. A reset value of zero is readable but does not provide
a known effective route. No automatic clock is inferred from the zero clock-off
bit. This restriction is an emulator scope boundary, not a claimed hardware fault.

## Supported behavior and ownership

Only aligned 32-bit accesses to this one address are accepted. Reads return the
stored register. Writes validate every field before publishing state. Supported
manual selections and gates remain independent across ports. Querying a manual
port returns its selected PLL and clock-off bit; it never reports clock readiness.
Querying an automatic route fails without changing output buffers.

All register changes require owner-confirmed quiescence. Identical writes are
accepted without it. This is a conservative model precondition, not a new
hardware status bit or a statement that physical hardware ignores active writes.
The future owner must establish power and sequencing before calling the model;
these functions neither establish those prerequisites nor advance time.

A global register reset restores zero. Device-2 FLR retains the register. Other
reset classes are unsupported. These operations do not reset unrelated devices,
assert PLL lock or imply that clocks survive a physical power loss.

Invalid addresses, widths, reserved bits, unsupported transitions, corrupted
state, null/overlapping output buffers and out-of-range ports fail explicitly.
Failed operations preserve state and caller outputs. Calls must be serialized.
The component is not connected to the separate Comet Lake MMIO profile or to the
WHP guest; KBL evidence is not silently generalized to another chipset.

## Validation

The focused regression first failed against the unimplemented reset. It covers
all 40 port/PLL/gate combinations, independent multiport updates, enable/gate
readback, FLR retention/global reset, no-op writes, rejected live changes,
automatic routing, reserved bits, address/width errors and buffer safety.

Four mutations are rejected: clearing state on FLR, using the wrong gate bit,
decoding the wrong PLL bits, and permitting live changes. The first mutation
pass exposed an inadequate quiescence test; a valid changed write now exercises
that failure independently of automatic-selection rejection. Clang static
analysis reported no diagnostics.

Run the source integration probe with:

```powershell
.venv-tools/Scripts/python.exe tools/trace_kbl_dpll_route.py
```

It hash-checks the pinned `intel_ddi.c` and `i915_reg.h`, compiles unchanged enable
and disable functions, and routes their MMIO read-modify-writes into the model.
Twenty port/PLL combinations complete enable, disable and re-enable with exact
selection/gate readback and other-port preservation. Lock helpers assert serial
ownership in the harness. Power and quiescence are explicit fixture inputs.
This is original-source host integration, not execution by Google's guest binary.

The focused test is included in `scripts/build-windows.ps1`. The complete native Windows
suite exited 0 with its terminal success marker; its log is
`logs/native-suite-kbl-dpll-route.log`. During that run, the automatic gate-write
restriction and focused quiescence test were tightened after the initial build.
The final component was rebuilt, its focused test rerun, and the original-source
probe rerun successfully. No main VM device wiring changed during the run.
Final focused/source output is in `logs/kbl-dpll-route-focused.log` and
`logs/kbl-dpll-route-source.log`; analysis is in `logs/kbl-dpll-route-analysis.plist`.

Both fresh original Gumboz boot logs contain `/sbin/init`, dm-verity, `TPM ready`
and `localhost login:`:

* `logs/cros-box-installed-tpm.log`, SHA-256
  `909fd509fd6b4fd1894682d908c24d411eb139b8be0cf084443bff00e8a09a0c`.
* `logs/fresh-20261117-regression-boot.log`, SHA-256
  `ebc5edfe7146e785ce1a346b4fba263b4bd4926e742d08a8f39b9121a6206b5d`.

Eve startup/console and explicit GPU/firmware-stop regressions remain passing.
These are compatibility checks of existing guest paths, not evidence that a
guest exercised this new standalone Intel routing component.

## Next dependency

The model now retains the manual route that a future clock owner can consult.
That owner still needs PLL configuration/readiness, power state and actual
transcoder sequencing before it can drive the [pixel timeline](kbl-vblank-timeline.md).
The [clock arithmetic audit](kbl-dp-clock-contract.md) distinguishes DP symbol
rate from pixel rate. Neither component establishes a running clock, working
i915 GPU, usable Intel DRM node or graphical login. The VirtIO renderer dependency,
Gumboz STRAP0 and original-firmware ASF01 remain separate blockers.

The [startup failure-path probe](kbl-clock-startup.md) establishes that PCODE
approval precedes CDCLK programming and that driver cached VCO can change even
when PLL lock polling fails. Neither routing state nor that cache proves readiness.
